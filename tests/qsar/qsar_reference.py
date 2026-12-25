#!/usr/bin/env python3
"""ecce-qsar pca, pls and predict against their stored output
(reference.tar.xz, written with numpy), option by option, numpy hidden (#1167).

    qsar_reference.py                 compare; exit 1 on a difference
    qsar_reference.py --store FILE    write a new reference
    qsar_reference.py --times         run times of large tables

Printed numbers must agree to one unit in the last place written, JSON numbers
to 1e-9 relative.  Standard library only.
"""
import argparse
import csv
import io
import os
import random
import re
import subprocess
import sys
import tarfile
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(ROOT, "tests", "xrd"))
from xrd_reference import NUMBER, hide_numpy, unit  # noqa: E402

SCRIPT = os.path.join(ROOT, "scripts", "ecce_qsar.py")
REFERENCE = os.path.join(HERE, "reference.tar.xz")


def table(path, head, rows):
    with open(path, "w", newline="", encoding="utf-8") as f:
        csv.writer(f).writerows([head] + rows)
    return path


def latent(path, n, k, rank, noise, seed):
    """n molecules, k descriptors of very different size that follow `rank`
    hidden numbers, and a measured value that follows two of them."""
    r = random.Random(seed)
    load = [[r.gauss(0, 1) for _ in range(rank)] for _ in range(k)]
    size = [10 ** r.uniform(-2, 3) for _ in range(k)]
    centre = [r.uniform(-5, 5) for _ in range(k)]
    rows = []
    for i in range(n):
        z = [r.gauss(0, 1) * (rank - j) for j in range(rank)]
        x = [size[j] * (centre[j] + sum(a * b for a, b in zip(z, load[j])) + noise * r.gauss(0, 1)) for j in range(k)]
        rows.append(["m%d" % i, "%.4f" % (7 + z[0] - 0.7 * z[-1] + 0.4 * r.gauss(0, 1))] + ["%.6g" % v for v in x])
    return table(path, ["name", "pIC50"] + ["d%d" % j for j in range(k)], rows)


def inputs(d):
    def at(name):
        return os.path.join(d, name)
    out = {
        "known": latent(at("known.csv"), 40, 12, 3, 0.3, 1),
        "wide": latent(at("wide.csv"), 16, 60, 4, 0.5, 2),
        "square": latent(at("square.csv"), 21, 21, 3, 0.8, 3),
        "large": latent(at("large.csv"), 200, 120, 5, 0.5, 4),
        "widest": latent(at("widest.csv"), 60, 300, 5, 0.5, 5),
    }
    # whole-number descriptors, one the sum of others: fewer directions than columns
    r = random.Random(6)
    rows = []
    for i in range(30):
        c, o, n, ring, bonds = (r.randint(2, 14), r.randint(0, 4), r.randint(0, 3), r.randint(0, 2), r.randint(0, 6))
        h = 2 * c + 2 + n - 2 * ring
        bp = 20 + 24 * c + 45 * o + 30 * n + r.gauss(0, 8)
        rows.append(["mol %d" % i, "no" if i in (4, 17) else "yes", "" if i == 9 else "%.1f" % bp, c, h, o, n, ring,
                     bonds, "%.3f" % (12.011 * c + 1.008 * h + 15.999 * o + 14.007 * n), c + o + n, 1,
                     "" if i == 3 else i, "x" if i == 8 else ""])
    out["counts"] = table(at("counts.csv"), ["name", "opt_converged", "bp (°C)", "a_nC", "a_nH", "a_nO", "a_nN", "rings",
                                             "b_rot", "Weight", "a_heavy", "const", "holes", "problems"], rows)
    # rows to predict: like the model's, far away, and with an empty cell
    with open(out["known"], newline="") as f:
        head, *old = list(csv.reader(f))
    new = [r[:] for r in old[:6]]
    new[1][2:] = ["%.6g" % (5 * float(v)) for v in new[1][2:]]
    new[2][5] = ""
    out["new"] = table(at("new.csv"), head[::-1], [r[::-1] for r in new])
    return out


PCA = "pca_scores.csv pca_loadings.csv pca_components.csv analysis_summary.txt analysis_components.csv"
PLS = ("pls_components.csv pls_scores.csv pls_vip.csv pls_predictions.csv analysis_summary.txt "
       "analysis_components.csv analysis_vip.csv")
Y = " --y pIC50"
BP = "|--y|bp (°C)"

# (name, arguments, files written).  {x} is a table, @x a file of the case, @ its
# folder; after a | come arguments that may hold blanks.
CASES = [
    ("pca-%s-%s" % (t, s), "pca {%s}%s --scale %s --outdir @" % (t, Y, s), PCA)
    for t in ("known", "wide", "square") for s in ("uv", "pareto", "ctr", "none")
] + [
    ("pca-json", "pca {known}" + Y + " --json", ""),
    ("pca-no-y", "pca {known} --json", ""),
    ("pca-fixed", "pca {wide}" + Y + " --components 6 --outdir @", PCA),
    ("pca-one", "pca {square}" + Y + " --components 1 --json", ""),
    ("pca-all", "pca {known}" + Y + " --components 50 --json", ""),
    ("pca-cv0", "pca {known}" + Y + " --cv 0 --outdir @", PCA),
    ("pca-cv3", "pca {known}" + Y + " --cv 3 --json", ""),
    ("pca-cv4", "pca {known}" + Y + " --cv 4 --outdir @", PCA),
    ("pca-exclude", "pca {known}" + Y + " --exclude d3 --exclude d7 --components 2 --outdir @", PCA),
    ("pca-counts", "pca {counts} --outdir @ --components 4" + BP, PCA),
    ("pca-unconverged", "pca {counts} --keep-unconverged --components 3 --outdir @" + BP, PCA),
    ("pca-no-column", "pca {known} --y pKa", ""),
] + [
    ("pls-%s-%s" % (t, s), "pls {%s}%s --scale %s --outdir @ --save-model @m.json" % (t, Y, s), PLS + " m.json")
    for t in ("known", "wide", "square") for s in ("uv", "pareto", "ctr", "none")
] + [
    ("pls-json", "pls {known}" + Y + " --json", ""),
    ("pls-fixed", "pls {wide}" + Y + " --components 5 --outdir @", PLS),
    ("pls-one", "pls {square}" + Y + " --components 1 --json", ""),
    ("pls-ols", "pls {known}" + Y + " --components 50 --json", ""),
    ("pls-cv0", "pls {known}" + Y + " --cv 0 --outdir @", PLS),
    ("pls-cv5", "pls {wide}" + Y + " --cv 5 --outdir @", PLS),
    ("pls-loo", "pls {square}" + Y + " --cv 21 --json", ""),
    ("pls-test-names", "pls {known}" + Y + " --test-names m1,m5,m30,m99 --outdir @ --save-model @m.json", PLS + " m.json"),
    ("pls-fraction", "pls {known}" + Y + " --test-fraction 0.25 --outdir @", PLS),
    ("pls-fraction-seed", "pls {known}" + Y + " --test-fraction 0.3 --seed 12345 --outdir @ --components 2", PLS),
    ("pls-permutations", "pls {known}" + Y + " --permutations 25 --outdir @", PLS + " pls_permutation.csv"),
    ("pls-permutations-seed", "pls {wide}" + Y + " --permutations 20 --seed 77 --components 2 --outdir @ --cv 5",
     PLS + " pls_permutation.csv"),
    ("pls-permutations-test", "pls {square}" + Y + " --permutations 10 --test-fraction 0.2 --seed 0 --json", ""),
    ("pls-exclude", "pls {known}" + Y + " --exclude d0 --outdir @", PLS),
    ("pls-counts", "pls {counts} --outdir @ --components 3 --permutations 10" + BP, PLS + " pls_permutation.csv"),
    ("pls-unconverged", "pls {counts} --keep-unconverged --outdir @" + BP, PLS),
    ("pls-no-y", "pls {known}", ""),
    ("predict", "predict {model} {new} --csv @p.csv", "p.csv"),
    ("predict-known", "predict {model} {known} --csv @p.csv", "p.csv"),
    ("predict-lacks", "predict {model} {wide} --csv @p.csv", "p.csv"),
    ("columns", "columns {counts}", ""),
]

# no stored output: only how long they take
LARGE = [
    ("pca, 200 x 120", "pca {large}" + Y),
    ("pca, 60 x 300", "pca {widest}" + Y),
    ("pca, 16 x 60", "pca {wide}" + Y),
    ("pls, 200 x 120", "pls {large}" + Y),
    ("pls, 200 x 120, 100 permutations", "pls {large}" + Y + " --permutations 100"),
    ("pls, 60 x 300, 100 permutations", "pls {widest}" + Y + " --permutations 100"),
]


def run(args, files, d, given):
    """[(name, bytes)] of a run: its text, exit code and files."""
    args, *rest = args.split("|")
    cmd = [given[a[1:-1]] if a.startswith("{") else os.path.join(d, a[1:]) if a.startswith("@") else a
           for a in args.split()] + rest
    p = subprocess.run([sys.executable, SCRIPT] + cmd, capture_output=True, cwd=d,
                       env=dict(os.environ, PYTHONIOENCODING="utf-8"))
    out = [("stdout.txt", p.stdout.replace(b"\r\n", b"\n")), ("stderr.txt", p.stderr.replace(b"\r\n", b"\n")),
           ("exit.txt", b"%d\n" % p.returncode)]
    for name in files.split():
        path = os.path.join(d, name)
        data = b""
        if os.path.exists(path):
            with open(path, "rb") as f:
                data = f.read()
            os.remove(path)
        out.append((name, data))
    return out


def differ(name, old, new, as_json):
    """(what is wrong or "", numbers that moved within the limit)."""
    if old == new:
        return "", 0
    a, b = old.decode("utf-8"), new.decode("utf-8")
    if NUMBER.sub("#", a) != NUMBER.sub("#", b):
        for x, y in zip(a.splitlines(), b.splitlines()):
            if NUMBER.sub("#", x) != NUMBER.sub("#", y):
                return "text %r, was %r" % (y[:120], x[:120]), 0
        return "%d lines, were %d" % (len(b.splitlines()), len(a.splitlines())), 0
    moved = 0
    for x, y in zip(NUMBER.findall(a), NUMBER.findall(b)):
        if x == y:
            continue
        u, v = float(x), float(y)
        if as_json:
            limit = 1e-9 * max(abs(u), 1e-3)
        elif name.startswith(("analysis", "std")):
            limit = 1.01 * max(unit(x), unit(y))
        else:                                       # tables have eight places, zeros at the end dropped
            limit = max(1.01e-8, 1e-12 * abs(u))
        if not abs(u - v) <= limit:
            return "%s, was %s" % (y, x), moved
        moved += 1
    return "", moved


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--store")
    p.add_argument("--times", action="store_true")
    p.add_argument("--only", default="", help="cases whose name starts with this")
    a = p.parse_args()
    with tempfile.TemporaryDirectory() as d:
        given = inputs(d)
        old = {}
        if not a.store:
            with tarfile.open(REFERENCE, "r:xz") as tar:
                for m in tar:
                    old[m.name] = tar.extractfile(m).read()
        # the stored model, so that `predict` is tested by itself
        given["model"] = os.path.join(d, "model.json")
        with open(given["model"], "wb") as f:
            f.write(dict(run(CASES[[c[0] for c in CASES].index("pls-known-uv")][1], "m.json", d, given))["m.json"]
                    if a.store else old["pls-known-uv/m.json"])
        if a.times:
            for name, args in LARGE:
                t = time.time()
                out = dict(run(args, "", d, given))
                print("%-34s %7.2f s%s" % (name, time.time() - t, "" if out["exit.txt"] == b"0\n" else "  FAILED"),
                      flush=True)
            return 0
        if a.store:
            with tarfile.open(a.store, "w:xz", preset=9) as tar:
                for name, args, files in CASES:
                    for f, data in run(args, files, d, given):
                        info = tarfile.TarInfo(name + "/" + f)
                        info.size = len(data)
                        tar.addfile(info, io.BytesIO(data))
            return 0
        bad = 0
        if not hide_numpy(d):
            bad += 1
            print("FAIL numpy could not be hidden from the runs")
        for name, args, files in CASES:
            if not name.startswith(a.only):
                continue
            for f, data in run(args, files, d, given):
                was = old[name + "/" + f]
                if name.startswith("predict") and f == "stderr.txt":
                    was, data = (re.sub(rb"\S*[/\\]", b"", t) for t in (was, data))
                wrong, moved = differ(f, was, data, f.endswith(".json") or ("--json" in args and f == "stdout.txt"))
                if wrong:
                    bad += 1
                    print("FAIL %s %s: %s" % (name, f, wrong))
                elif moved:
                    print("ok   %s %s: %d last digits moved" % (name, f, moved))
        print("%d of %d cases compared, %d failures" % (
            sum(c[0].startswith(a.only) for c in CASES), len(CASES), bad))
        return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
