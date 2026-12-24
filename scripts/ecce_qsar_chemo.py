"""Principal component analysis for QSAR tables (#961).

Standard library only: tables are lists of rows, and the sums run in ECCE's
ecce-numerics (src/util/numerics/Latent.C).  Scaling follows SIMCA's names (uv: unit variance,
pareto, ctr: centre only).  Cross-validation of the components is Wold's
element-wise scheme (elements left out in a diagonal pattern in 7 groups, the
model fitted to the rest by iterated imputation), which is what makes the
PRESS fall and rise with the number of components for PCA; leaving out whole
rows would only ever favour more components.

  R2X(a)   share of the sum of squares in component a
  Q2(a)    1 - PRESS(a)/PRESS(a-1), PRESS(0) the sum of squares
  T2       Hotelling's T2 = sum_a t_a^2 / s_a^2, limit from the F distribution
  DModX    residual distance to the model, normalised (Eriksson et al.,
           Multi- and Megavariate Data Analysis): s_i = sqrt(e_i.e_i/(K-A)),
           S0 = sqrt(E.E/((N-A-1)(K-A))), DModX = s_i/S0, limit sqrt(F)
"""
import array
import math
import os
import random
import shutil
import subprocess

SCALINGS = ("uv", "pareto", "ctr", "none")      # numbered in this order in Latent.H


# ---- F distribution without scipy --------------------------------------------

def _betacf(a, b, x):
    tiny = 1e-300
    qab, qap, qam = a + b, a + 1.0, a - 1.0
    c, d = 1.0, 1.0 - qab * x / qap
    d = 1.0 / (d if abs(d) > tiny else tiny)
    h = d
    for m in range(1, 400):
        m2 = 2 * m
        aa = m * (b - m) * x / ((qam + m2) * (a + m2))
        d = 1.0 + aa * d
        d = 1.0 / (d if abs(d) > tiny else tiny)
        c = 1.0 + aa / c
        c = c if abs(c) > tiny else tiny
        h *= d * c
        aa = -(a + m) * (qab + m) * x / ((a + m2) * (qap + m2))
        d = 1.0 + aa * d
        d = 1.0 / (d if abs(d) > tiny else tiny)
        c = 1.0 + aa / c
        c = c if abs(c) > tiny else tiny
        delta = d * c
        h *= delta
        if abs(delta - 1.0) < 1e-14:
            break
    return h


def betainc(a, b, x):
    """Regularised incomplete beta function I_x(a, b)."""
    if x <= 0.0:
        return 0.0
    if x >= 1.0:
        return 1.0
    lbeta = math.lgamma(a + b) - math.lgamma(a) - math.lgamma(b)
    front = math.exp(lbeta + a * math.log(x) + b * math.log1p(-x))
    if x < (a + 1.0) / (a + b + 2.0):
        return front * _betacf(a, b, x) / a
    return 1.0 - front * _betacf(b, a, 1.0 - x) / b


def f_cdf(x, d1, d2):
    if x <= 0:
        return 0.0
    return betainc(d1 / 2.0, d2 / 2.0, d1 * x / (d1 * x + d2))


def f_ppf(p, d1, d2):
    """Quantile of the F distribution by bisection."""
    lo, hi = 0.0, 1.0
    while f_cdf(hi, d1, d2) < p:
        hi *= 2.0
        if hi > 1e12:
            return float("inf")
    for _ in range(200):
        mid = 0.5 * (lo + hi)
        if f_cdf(mid, d1, d2) < p:
            lo = mid
        else:
            hi = mid
    return 0.5 * (lo + hi)


# ---- the program with the sums ----------------------------------------------------

def find_numerics():
    """ECCE's program for the numbers, in <home>/bin (this file: <home>/scripts)."""
    given = os.environ.get("ECCE_NUMERICS")
    if given:
        if shutil.which(given):
            return shutil.which(given)
        raise ValueError("ecce-numerics not found at %s (ECCE_NUMERICS)" % given)
    exe = "ecce-numerics.exe" if os.name == "nt" else "ecce-numerics"
    here = os.path.dirname(os.path.abspath(__file__))
    dirs = [os.path.join(os.path.dirname(here), "bin"), here]
    if os.environ.get("ECCE_HOME"):
        dirs.insert(0, os.path.join(os.environ["ECCE_HOME"], "bin"))
    for d in dirs:
        if os.access(os.path.join(d, exe), os.X_OK):
            return os.path.join(d, exe)
    p = shutil.which("ecce-numerics")
    if p:
        return p
    raise ValueError("ECCE's ecce-numerics program is not installed; set ECCE_NUMERICS to its path")


def _numerics(what, X, scaling, components, groups, **blocks):
    """{name: numbers} from `ecce-numerics qsar-WHAT`."""
    if scaling not in SCALINGS:
        raise ValueError("scaling must be one of %s" % ", ".join(SCALINGS))
    blocks.update(rows=[len(X)], columns=[len(X[0])], x=[v for row in X for v in row],
                  scaling=[SCALINGS.index(scaling)], components=[components], groups=[groups or 0])
    ask = []
    for name, v in blocks.items():
        data = array.array("d", v)
        ask += [b"%s %d\n" % (name.encode(), len(data)), data.tobytes()]
    p = subprocess.run([find_numerics(), "qsar-" + what], input=b"".join(ask), stdout=subprocess.PIPE,
                       stderr=subprocess.PIPE, creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
    if p.returncode:
        said = p.stderr.decode("utf-8", "replace").strip().splitlines()
        raise ValueError(said[-1] if said else "ecce-numerics stopped with code %d" % p.returncode)
    out, at = {}, 0
    while at < len(p.stdout):
        end = p.stdout.index(b"\n", at)
        name, _, count = p.stdout[at:end].decode("ascii").split()
        data = array.array("d")
        at = end + 1 + 8 * int(count)
        data.frombytes(p.stdout[end + 1:at])
        out[name] = data.tolist()
    return out


def _rows(v, columns):
    return [v[i:i + columns] for i in range(0, len(v), columns)] if columns else []


def _dot(a, b):
    return sum(x * y for x, y in zip(a, b))


def _ratio(a, b):
    return a / b if b else float("nan")


def _running(v):
    out, total = [], 0.0
    for x in v:
        total += x
        out.append(total)
    return out


class RandomOrder:
    """Random orders of 0..n-1 from a seed: the Mersenne Twister and the draws of
    numpy's RandomState.permutation, so that a
    seed gives the same molecules on every system and as in older versions."""

    def __init__(self, seed):
        if not 0 <= seed < 2 ** 32:
            raise ValueError("the seed must be between 0 and 4294967295")
        state = [seed]
        for i in range(1, 624):
            state.append((1812433253 * (state[-1] ^ (state[-1] >> 30)) + i) & 0xffffffff)
        self._r = random.Random()
        self._r.setstate((3, tuple(state) + (624,), None))

    def permutation(self, n):
        order = list(range(n))
        for i in range(n - 1, 0, -1):
            j = self._r.getrandbits(32) & ((1 << i.bit_length()) - 1)
            while j > i:
                j = self._r.getrandbits(32) & ((1 << i.bit_length()) - 1)
            order[i], order[j] = order[j], order[i]
        return order


# ---- preprocessing --------------------------------------------------------------

def usable_columns(X, names=None, eps=1e-12):
    """Indices of the columns that are finite in every row and not constant,
    and the reasons the others were left out."""
    keep, why = [], {}
    for j, c in enumerate(zip(*X)):
        n = names[j] if names else j
        if not all(map(math.isfinite, c)):
            why[n] = "missing values"
        elif max(c) - min(c) <= eps * max(1.0, max(c), -min(c)):
            why[n] = "constant"
        else:
            keep.append(j)
    return keep, why


def _diagnostics(res, scores, rest):
    """Hotelling's T2 and DModX of the rows of the model, with their limits;
    rest: what the model leaves of each row's sum of squares."""
    n, k, a = res["n"], res["k"], res["ncomp"]
    s2 = [sum(t * t for t in c) / (n - 1) for c in zip(*scores)]
    res["score_var"] = s2
    res["t2"] = [sum(t * t / s for t, s in zip(row, s2)) for row in scores]
    res["t2_limit"] = (a * (n * n - 1.0) / (n * (n - a)) * f_ppf(0.95, a, n - a)
                       if n > a else float("nan"))
    nan = float("nan")
    res["dmodx"], res["dmodx_limit"], res["s0"] = [nan] * n, nan, nan
    if k > a and n > a + 1:
        s0 = res["s0"] = math.sqrt(sum(rest) / ((n - a - 1) * (k - a)))
        res["dmodx"] = [math.sqrt(e / (k - a)) / s0 if s0 > 0 else 0.0 for e in rest]
        res["dmodx_limit"] = math.sqrt(f_ppf(0.95, k - a, (n - a - 1) * (k - a)))


# ---- PCA ----------------------------------------------------------------------------

def pca_model(X, scaling="uv", ncomp=None, cv_groups=7, max_comp=10, limit=0.05):
    """Fit PCA to the table X (N x K).  `ncomp` None: add components while the
    cross-validated Q2 of the component exceeds `limit` (SIMCA's significance
    rule), up to max_comp.  Returns a dict of lists and numbers."""
    n, k = len(X), len(X[0])
    r = _numerics("pca", X, scaling, min(max_comp if ncomp is None else ncomp, n - 1, k), cv_groups)
    ss, sst, press = r["squares"], r["total"][0], r["press"] or None
    amax = len(ss)                  # fewer than asked for where the table has fewer directions
    q2 = q2cum = None
    if press:
        q2 = [1.0 - _ratio(press[a], press[a - 1]) for a in range(1, amax + 1)]
        q2cum = [1.0 - _ratio(press[a], press[0]) for a in range(1, amax + 1)]
    if ncomp is None:
        a = 0
        while a < amax and (q2 is None or q2[a] > limit):
            a += 1
        a = max(a, 1)
    else:
        a = amax
    rest = _rows(r["rest"], n)[a - 1]
    res = {
        "scaling": scaling, "n": n, "k": k, "ncomp": a, "mean": r["mean"], "scale": r["scale"],
        "scores": [t[:a] for t in _rows(r["scores"], amax)],
        "loadings": [p[:a] for p in _rows(r["loadings"], amax)],
        "eigenvalues": [s / (n - 1) for s in ss],
        "r2x": [s / sst for s in ss], "r2x_cum": [s / sst for s in _running(ss)],
        "q2": q2, "q2_cum": q2cum, "press": press, "ss_total": sst, "sse": sum(rest),
    }
    _diagnostics(res, res["scores"], rest)
    return res


def _project(X, mean, scale, axes):
    """(scaled rows, their products with the columns of axes)"""
    Xs = [[(v - m) / s for v, m, s in zip(row, mean, scale)] for row in X]
    axes = list(zip(*axes))
    return Xs, [[_dot(row, c) for c in axes] for row in Xs]


def pca_project(model, Xnew):
    """Scores of new rows (same columns) in the model."""
    return _project(Xnew, model["mean"], model["scale"], model["loadings"])[1]


# ---- PLS (one response) -------------------------------------------------------------
#
#  NIPALS PLS1 on preprocessed X and y.  Cross-validation leaves out every G-th
#  row in turn and scales the training rows alone, so Q2 does not borrow the
#  left-out rows' means and spreads.  A component is kept while
#  PRESS(a)/PRESS(a-1) <= 0.95^2 (SIMCA's rule, Q2 of the component >= 0.0975).
#  RMSEE = sqrt(SSE/(N-A-1)) on the training rows, RMSECV = sqrt(PRESS/N),
#  RMSEP = sqrt(mean squared error) on rows kept out of the fit.

def pls_fit(X, y, scaling, ncomp, groups=0):
    """The components alone: weights, scores, loadings and star (w*) by row, q,
    coef (scaled coefficients of the models with 1, 2, ... components), rest and
    crossed (N x A cross-validated predictions, None without groups)."""
    r = _numerics("pls", X, scaling, ncomp, groups, y=y)
    a = len(r["q"])
    if not a:
        raise ValueError("no descriptor varies together with the measured value")
    for key in ("weights", "scores", "loadings", "star", "crossed"):
        r[key] = _rows(r[key], a)
    r["coef"] = _rows(r["coef"], len(X[0]))
    r["rest"] = _rows(r["rest"], len(X))
    r["crossed"] = r["crossed"] or None
    return r


def _squares(a, b):
    return sum((x - y) ** 2 for x, y in zip(a, b))


def pls_model(X, y, scaling="uv", ncomp=None, cv_groups=7, max_comp=10,
              test=None, permutations=0, seed=1):
    """PLS1 of y on X.  `test` is true for the rows kept out of the fit.
    ncomp None: chosen by cross-validation.  Returns a dict."""
    test = [False] * len(y) if test is None else test
    train = [i for i, t in enumerate(test) if not t]
    held = [i for i, t in enumerate(test) if t]
    Xt, yt = [X[i] for i in train], [y[i] for i in train]
    n, k = len(Xt), len(X[0])
    if n < 3:
        raise ValueError("fewer than 3 rows are left for the fit")
    crossed = bool(cv_groups) and cv_groups > 1 and n >= cv_groups
    r = pls_fit(Xt, yt, scaling, min(max_comp if ncomp is None else ncomp, n - 2, k), cv_groups if crossed else 0)
    amax, ym, ysd, q = len(r["q"]), r["ymean"][0], r["yscale"][0], r["q"]
    tt = [sum(t * t for t in c) for c in zip(*r["scores"])]
    pp = [sum(p * p for p in c) for c in zip(*r["loadings"])]
    ssy_a = [qa * qa * t for qa, t in zip(q, tt)]
    ssx_a = [t * p for t, p in zip(tt, pp)]
    sst = _squares(yt, [ym] * n)
    ssx = sum(r["rest"][0]) + ssx_a[0]      # of the whole table: the first component and what it leaves
    res = {"scaling": scaling, "n": n, "k": k, "x_mean": r["mean"], "x_scale": r["scale"],
           "y_mean": ym, "y_scale": ysd, "weights": r["weights"], "scores": r["scores"],
           "loadings": r["loadings"], "yloadings": q, "n_test": len(held),
           "r2y": [s * ysd ** 2 / sst for s in ssy_a], "r2y_cum": [s * ysd ** 2 / sst for s in _running(ssy_a)],
           "r2x": [s / ssx for s in ssx_a], "r2x_cum": [s / ssx for s in _running(ssx_a)],
           "press": None, "q2": None, "q2_cum": None, "cv_predicted": None, "rmsecv": None}
    if crossed:
        press = [_squares(yt, c) for c in zip(*r["crossed"])]
        res["press"] = press
        res["q2_cum"] = [1.0 - p / sst for p in press]
        res["q2"] = [1.0 - _ratio(p, before) for p, before in zip(press, [sst] + press)]
        res["cv_predicted"] = r["crossed"]
        res["rmsecv"] = [math.sqrt(p / n) for p in press]
    if ncomp is None:
        a = 0
        if crossed:
            while a < amax and res["q2"][a] >= 0.0975:
                a += 1
        a = max(a, 1)
    else:
        a = amax
    res["ncomp"] = a
    b = res["coef_scaled"] = r["coef"][a - 1]
    res["coef"] = [v * ysd / s for v, s in zip(b, r["scale"])]
    res["intercept"] = ym - _dot(r["mean"], res["coef"])
    res["fitted"] = pls_predict(res, Xt)
    sse = _squares(yt, res["fitted"])
    res["rmsee"] = math.sqrt(sse / max(n - a - 1, 1))
    res["r2y_final"] = 1.0 - sse / sst
    res["q2_final"] = res["q2_cum"][a - 1] if crossed else None
    # VIP: weights scaled by the share of y explained per component
    ww = [sum(w * w for w in c) for c in zip(*r["weights"])]
    res["vip"] = [math.sqrt(k * sum(w * w / l * s for w, l, s in zip(row[:a], ww, ssy_a)) / sum(ssy_a[:a]))
                  for row in r["weights"]]
    _diagnostics(res, [t[:a] for t in r["scores"]], r["rest"][a - 1])
    res["wstar"] = [s[:a] for s in r["star"]]
    res["train_index"], res["test_index"] = train, held
    res["test_predicted"] = res["rmsep"] = res["q2_ext"] = None
    if held:
        yh = [y[i] for i in held]
        res["test_predicted"] = pls_predict(res, [X[i] for i in held])
        off = _squares(yh, res["test_predicted"])
        res["rmsep"] = math.sqrt(off / len(held))
        res["q2_ext"] = 1.0 - _ratio(off, _squares(yh, [ym] * len(held)))
    if permutations:
        res["permutation"] = pls_permutation(Xt, yt, scaling, a, permutations, cv_groups, seed)
    return res


def pls_predict(model, Xnew):
    """y for new rows (columns as in the fit)."""
    return [_dot(row, model["coef"]) + model["intercept"] for row in Xnew]


def pls_diagnose(model, Xnew):
    """Hotelling T2 and DModX of new rows in a PLS model, with the model's own
    scales; rows far outside the limits are outside its domain."""
    a, k = model["ncomp"], len(model["x_mean"])
    Xs, scores = _project(Xnew, model["x_mean"], model["x_scale"], model["wstar"])
    loadings = [p[:a] for p in model["loadings"]]
    t2 = [sum(t * t / s for t, s in zip(row, model["score_var"])) for row in scores]
    s0 = model["s0"]
    dm = []
    for x, t in zip(Xs, scores):
        left = sum((v - _dot(t, p)) ** 2 for v, p in zip(x, loadings))
        dm.append(math.sqrt(left / (k - a)) / s0 if k > a and s0 else float("nan"))
    return t2, dm


def _intercept(x, y):
    """Of the least-squares line."""
    mx, my = sum(x) / len(x), sum(y) / len(y)
    return my - mx * _ratio(sum((u - mx) * (v - my) for u, v in zip(x, y)), sum((u - mx) ** 2 for u in x))


def pls_permutation(X, y, scaling, a, n_perm, cv_groups, seed):
    """Y-permutation test: R2Y and Q2Y of models of permuted y against the
    correlation of the permuted with the true y, and the intercepts of the
    regression lines at zero correlation (Eriksson et al.: R2 intercept below
    0.3-0.4 and Q2 intercept below 0.05 mean the model is not by chance)."""
    n = len(y)
    draw = RandomOrder(seed)
    orders = [list(range(n))] + [draw.permutation(n) for _ in range(n_perm)]
    r = _numerics("permute", X, scaling, a, cv_groups, y=y, orders=[i for o in orders for i in o])
    mean = sum(y) / n
    d = [v - mean for v in y]
    corr = [1.0] + [abs(_dot(d, [d[i] for i in o]) / _dot(d, d)) for o in orders[1:]]
    q2 = r["q2"] if cv_groups and cv_groups > 1 else [float("nan")] * len(orders)
    return {"correlation": corr, "r2": r["r2"], "q2": q2,
            "r2_intercept": _intercept(corr, r["r2"]), "q2_intercept": _intercept(corr, q2)}
