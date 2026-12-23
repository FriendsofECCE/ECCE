#!/usr/bin/env python3
"""PCA and PLS of scripts/ecce_qsar_chemo.py against scikit-learn (#961).

Data: the wine and diabetes sets that ship inside scikit-learn (published,
no download), cut down to small tables; constant columns, missing values,
all scalings and more descriptors than molecules are covered.  Skips (77)
without scikit-learn.
"""
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(HERE)), "scripts"))
import ecce_qsar_chemo as CH  # noqa: E402

try:
    from sklearn.cross_decomposition import PLSRegression
    from sklearn.datasets import load_diabetes, load_wine
    from sklearn.decomposition import PCA
    from sklearn.model_selection import PredefinedSplit, cross_val_predict
except ImportError:
    print("scikit-learn not installed, skipped")
    sys.exit(77)

fails = []


def check(c, msg):
    if not c:
        fails.append(msg)
        print("FAIL:", msg)


def ref_scale(X, scaling):
    """The scaling written out again: uv = (x-mean)/sd, pareto = /sqrt(sd),
    ctr = centre only, none = nothing (not even centred)."""
    mu = X.mean(0) if scaling != "none" else 0 * X[0]
    sd = X.std(0, ddof=1)
    div = {"uv": sd, "pareto": np.sqrt(sd)}.get(scaling, np.ones_like(sd))
    return (X - mu) / div


wine = load_wine().data
rng = np.random.RandomState(3)
sub = wine[rng.permutation(len(wine))[:40]]

# ---- PCA ----
cases = {"wine 40 x 13": sub, "wine 8 x 13 (more descriptors than molecules)": sub[:8]}
for label, X in cases.items():
    for sc in CH.SCALINGS:
        Xs = ref_scale(X, sc)
        a = min(4, X.shape[0] - 1)
        m = CH.pca_model(X, sc, ncomp=a, cv_groups=0)
        # sklearn centres, so for "none" feed it the uncentred data through a
        # zero-mean trick: compare with an SVD of the raw matrix instead
        if sc == "none":
            U, s, Vt = np.linalg.svd(Xs, full_matrices=False)
            ev = s[:a] ** 2 / (X.shape[0] - 1)
            check(np.allclose(m["eigenvalues"][:a], ev, rtol=1e-9), "%s %s eigenvalues" % (label, sc))
            continue
        sk = PCA(a, svd_solver="full").fit(Xs)
        tag = "%s, %s" % (label, sc)
        check(np.allclose(m["eigenvalues"][:a], sk.explained_variance_, rtol=1e-9), tag + ": eigenvalues")
        check(np.allclose(m["r2x"][:a], sk.explained_variance_ratio_, rtol=1e-9), tag + ": explained variance")
        # sign: ours has the largest loading of each component positive
        Pk, Tk = sk.components_.T.copy(), sk.transform(Xs)
        j = np.abs(Pk).argmax(0)
        fl = np.sign(Pk[j, np.arange(a)])
        check(np.allclose(m["loadings"], Pk * fl, atol=1e-8), tag + ": loadings")
        check(np.allclose(m["scores"], Tk * fl, atol=1e-8), tag + ": scores")
        check(np.all(m["loadings"][np.abs(m["loadings"]).argmax(0), np.arange(a)] > 0), tag + ": sign convention")

# constant column and missing values: usable_columns drops both
X = np.c_[sub, np.full(len(sub), 2.5)]
X[3, 5] = np.nan
keep, why = CH.usable_columns(X)
check(13 in [j for j in range(14) if j not in keep] and 5 not in keep and len(keep) == 12,
      "constant and incomplete columns are left out")
mk = CH.pca_model(X[:, keep], "uv", ncomp=3, cv_groups=0)
mr = CH.pca_model(np.delete(sub, 5, 1), "uv", ncomp=3, cv_groups=0)
check(np.allclose(mk["scores"], mr["scores"], atol=1e-8), "PCA after dropping equals PCA without those columns")

# projection of new rows = sklearn transform
Xs = ref_scale(sub[:30], "uv")
m = CH.pca_model(sub[:30], "uv", ncomp=3, cv_groups=0)
sk = PCA(3, svd_solver="full").fit(Xs)
fl = np.sign(sk.components_.T[np.abs(sk.components_.T).argmax(0), np.arange(3)])
mu, sd = sub[:30].mean(0), sub[:30].std(0, ddof=1)
check(np.allclose(CH.pca_project(m, sub[30:]), sk.transform((sub[30:] - mu) / sd) * fl, atol=1e-8),
      "projection of new rows")

# ---- PLS ----
dia = load_diabetes(scaled=False)
Xd, yd = dia.data[:80], dia.target[:80]
for label, (X, y) in {"diabetes 80 x 10": (Xd, yd),
                      "wine 8 x 13": (sub[:8], sub[:8, 0] * 2 - sub[:8, 6])}.items():
    for sc in ("uv", "pareto", "ctr"):
        a = 3 if X.shape[0] > 10 else 2
        m = CH.pls_model(X, y, sc, ncomp=a, cv_groups=0)
        Xs = ref_scale(X, sc)
        ys = (y - y.mean()) / y.std(ddof=1)
        sk = PLSRegression(a, scale=False).fit(Xs, ys)
        tag = "%s, %s" % (label, sc)
        b = sk.coef_.ravel() if sk.coef_.shape[0] == 1 else sk.coef_.ravel()
        check(np.allclose(b, m["coef_scaled"], atol=1e-7), tag + ": coefficients")
        pred = sk.predict(Xs).ravel() * y.std(ddof=1) + y.mean()
        check(np.allclose(pred, m["fitted"], atol=1e-6), tag + ": fitted values")
        check(np.allclose(CH.pls_predict(m, X), pred, atol=1e-6), tag + ": prediction in original units")
        r2 = 1 - ((y - pred) ** 2).sum() / ((y - y.mean()) ** 2).sum()
        check(abs(r2 - m["r2y_final"]) < 1e-9, tag + ": R2")
        check(np.allclose(np.abs(sk.x_scores_), np.abs(m["scores"][:, :a]), atol=1e-7), tag + ": scores")

# Q2 by cross-validation: leave out every 7th row (i mod 7), rescale on the
# training rows, sklearn does the same through a predefined split
X, y = Xd, yd
n = len(y)
folds = np.arange(n) % 7
for a in (1, 2, 4):
    m = CH.pls_model(X, y, "uv", ncomp=a, cv_groups=7)
    pr = np.zeros(n)
    for g in range(7):
        te = folds == g
        mu, sd = X[~te].mean(0), X[~te].std(0, ddof=1)
        ym, ysd = y[~te].mean(), y[~te].std(ddof=1)
        sk = PLSRegression(a, scale=False).fit((X[~te] - mu) / sd, (y[~te] - ym) / ysd)
        pr[te] = sk.predict((X[te] - mu) / sd).ravel() * ysd + ym
    q2 = 1 - ((y - pr) ** 2).sum() / ((y - y.mean()) ** 2).sum()
    check(abs(q2 - m["q2_final"]) < 1e-9, "Q2 with %d components: %.6f vs %.6f" % (a, m["q2_final"], q2))

# sklearn's own scale=True (it uses ddof=1 too) gives the same model
sk = PLSRegression(3, scale=True).fit(Xd, yd)
m = CH.pls_model(Xd, yd, "uv", ncomp=3, cv_groups=0)
check(np.allclose(sk.predict(Xd).ravel(), CH.pls_predict(m, Xd), atol=1e-6), "sklearn scale=True predictions")

if fails:
    print("%d failures" % len(fails))
    sys.exit(1)
print("sklearn comparison OK")
