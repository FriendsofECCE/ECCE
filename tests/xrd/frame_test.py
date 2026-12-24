#!/usr/bin/env python3
"""scripts/ecce_xrd.py rotating-crystal detector frame against independent
checks (#985, #972).

    tests/xrd/frame_test.py

 1. Every recorded NaCl (Mo Ka) reflection obeys Bragg's law at its 2theta.
 2. Its detector position is the scattered-beam direction k + R(phi) U G, with
    the rotation, orientation and G recomputed here from the CSV and the cell.
 3. A full turn about a cell axis records every reflection that a brute-force
    scan over phi finds on the detector (sign changes of |k + g|^2 - k^2).
 4. KCl: the all-odd reflections are below 1 % of 200.
 5. Same --seed gives the same image, another seed another noise; overlays
    change only the PNG, not the .npy or .csv.
Exit 77 (skip) without numpy.
"""
import csv
import math
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
try:
    import numpy as np
except ImportError:
    print("SKIP: numpy is not installed")
    sys.exit(77)

TOOL = os.path.join(ROOT, "scripts", "ecce_xrd.py")
CIF = os.path.join(ROOT, "tests", "fixtures", "cif")
sys.path.insert(0, os.path.join(ROOT, "scripts"))
import xrd_arrays as ecce_xrd  # noqa: E402
LAM = ecce_xrd.DOUBLETS["mo"][0]   # Mo Ka1, the frame's default; read, not copied
A_NACL = 5.6402
failures = []


def check(ok, what, detail=""):
    print(("ok   " if ok else "FAIL ") + what + ("" if ok else "   " + str(detail)))
    if not ok:
        failures.append(what)


def run(tmp, name, *args):
    p = subprocess.run([sys.executable, TOOL, "frame", os.path.join(CIF, name + ".cif")] + list(args),
                       capture_output=True, text=True)
    if p.returncode:
        raise RuntimeError(p.stderr)
    return p.stdout


def read_csv(path):
    with open(path) as f:
        r = list(csv.DictReader(f))
    return {"hkl": np.array([[int(x["h"]), int(x["k"]), int(x["l"])] for x in r]),
            **{k: np.array([float(x[k]) for x in r]) for k in ("x", "y", "phi", "tt", "d", "I", "F", "absent")}}


def rot(axis, deg):
    ax = np.array(axis, float)
    ax /= np.linalg.norm(ax)
    t = math.radians(deg)
    c, s = math.cos(t), math.sin(t)
    x, y, z = ax
    return np.array([[c + x * x * (1 - c), x * y * (1 - c) - z * s, x * z * (1 - c) + y * s],
                     [y * x * (1 - c) + z * s, c + y * y * (1 - c), y * z * (1 - c) - x * s],
                     [z * x * (1 - c) - y * s, z * y * (1 - c) + x * s, c + z * z * (1 - c)]])


def euler(a, b, c):
    return rot([0, 0, 1], a) @ rot([1, 0, 0], b) @ rot([0, 0, 1], c)


def main():
    tmp = tempfile.mkdtemp(prefix="frame_test_")
    base = ["--no-noise", "--pixels", "200"]

    # 1 and 2: a general orientation, 30 degrees about the vertical axis
    f1 = os.path.join(tmp, "a.csv")
    run(tmp, "nacl", "--source", "mo", "--phi", "0", "--osc", "30", "--axis", "y",
        "--orient", "23,17,11", *base, "--out", f1)
    r = read_csv(f1)
    with open(f1) as f:
        header = next(csv.reader(f))
    check(header == ["h", "k", "l", "x", "y", "phi", "tt", "d", "I", "F", "absent"],
          "original frame CSV columns unchanged; |F| and extinct flag appended")
    lat, sym, frac, occ = ecce_xrd.read_periodic(os.path.join(CIF, "nacl.cif"))
    gl = np.linalg.norm(r["hkl"] @ np.linalg.inv(lat).T, axis=1)
    expected_f2 = ecce_xrd.structure_factors2(sym, frac, occ, r["hkl"], gl / 2, 1.5)
    check(np.allclose(r["F"] ** 2, expected_f2, rtol=3e-5, atol=1e-12),
          "frame |F| comes from the structure factor before Lorentz and polarisation")
    extinct = r["absent"].astype(bool)
    check(extinct.any() and (~extinct).any() and np.all(r["F"][extinct] < 1e-3 * r["F"].max()),
          "extinct reflections retained and flagged for hovering")
    n = len(r["I"])
    check(n > 20, "NaCl frame records reflections", n)
    d = A_NACL / np.sqrt((r["hkl"] ** 2).sum(axis=1))
    bragg = np.degrees(2 * np.arcsin(LAM / (2 * d)))
    check(np.abs(bragg - r["tt"]).max() < 1e-3, "Bragg's law at every recorded 2theta",
          np.abs(bragg - r["tt"]).max())
    check(((r["phi"] >= -1e-3) & (r["phi"] <= 30 + 1e-3)).all(), "crossing angles lie in the oscillation")
    U = euler(23, 17, 11)
    worst = 0.0
    for i in range(n):
        g = U @ (r["hkl"][i] / A_NACL)
        ko = rot([0, 1, 0], r["phi"][i]) @ g + np.array([0, 0, 1 / LAM])
        worst = max(worst, abs(np.linalg.norm(ko) * LAM - 1),
                    abs(90 * ko[0] / ko[2] - r["x"][i]) / 1e3, abs(90 * ko[1] / ko[2] - r["y"][i]) / 1e3)
    check(worst < 1e-4, "detector position is the scattered-beam direction", worst)

    # 3: a full turn about b with the cell axes along the lab axes
    f2 = os.path.join(tmp, "b.csv")
    run(tmp, "nacl", "--source", "mo", "--osc", "360", "--axis", "y", "--orient", "0,0,0",
        *base, "--out", f2)
    r = read_csv(f2)
    got = {tuple(int(v) for v in h) for h, absent in zip(r["hkl"], r["absent"]) if not absent}
    k = 1 / LAM
    hm = 12
    rng = range(-hm, hm + 1)
    hkl = np.array([(h, kk, l) for h in rng for kk in rng for l in rng
                    if h % 2 == kk % 2 == l % 2 and (h, kk, l) != (0, 0, 0)], float)
    exp = set()
    ph = np.radians(np.arange(0, 360.0, 0.02))
    for hh in hkl:
        g = hh / A_NACL
        if np.linalg.norm(g) > 2 * k:
            continue
        # |g(phi) + k0|^2 - k^2 for the spindle along y: g turns in the x-z plane
        gx = g[0] * np.cos(ph) + g[2] * np.sin(ph)
        gz = -g[0] * np.sin(ph) + g[2] * np.cos(ph)
        fz = (gx ** 2 + g[1] ** 2 + (gz + k) ** 2) - k * k
        for j in np.nonzero(np.sign(fz[:-1]) * np.sign(fz[1:]) <= 0)[0]:
            kx, ky, kz = gx[j], g[1], gz[j] + k
            if kz > 0 and abs(90 * kx / kz) < 75 and abs(90 * ky / kz) < 75:
                exp.add(tuple(int(v) for v in hh))
    missing = exp - got
    extra = got - exp
    check(len(exp) > 50 and not missing and not extra,
          "full turn: every reflection on the detector is recorded, none else",
          (sorted(missing)[:5], sorted(extra)[:5]))

    # 4: KCl all-odd against 200
    f3 = os.path.join(tmp, "c.csv")
    run(tmp, "kcl", "--source", "mo", "--osc", "360", "--axis", "y", "--orient", "0,0,0",
        *base, "--out", f3)
    r = read_csv(f3)
    odd = (r["hkl"] % 2 != 0).all(axis=1)
    h200 = (np.sort(np.abs(r["hkl"]), axis=1) == [0, 0, 2]).all(axis=1)
    check(odd.any() and h200.any() and r["I"][odd].max() < 0.01 * r["I"][h200].mean(),
          "KCl all-odd reflections are below 1 % of 200",
          (r["I"][odd].max() / r["I"][h200].mean()) if odd.any() and h200.any() else "none")

    # 5: determinism
    npys = []
    for seed in (4, 4, 5):
        p = os.path.join(tmp, "s%d_%d.npy" % (seed, len(npys)))
        run(tmp, "nacl", "--seed", str(seed), "--pixels", "120", "--osc", "10", "--out", p)
        npys.append(np.load(p))
    check(np.array_equal(npys[0], npys[1]), "same seed, same image")
    check(not np.array_equal(npys[0], npys[2]), "another seed, other noise")
    a = os.path.join(tmp, "o1.npy")
    b = os.path.join(tmp, "o2.npy")
    run(tmp, "nacl", "--pixels", "120", "--out", a)
    run(tmp, "nacl", "--pixels", "120", "--label", "5", "--rings", "--out", b,
        "--out", os.path.join(tmp, "o.png"))
    check(np.array_equal(np.load(a), np.load(b)), "overlays leave the data alone")
    check(os.path.getsize(os.path.join(tmp, "o.png")) > 500, "PNG written")

    background, stopped = (
        np.array(ecce_xrd.script.frame_image([], 100, 90, 200, noise=False, beamstop=b)[0]).reshape(200, 200)
        for b in (False, True))
    yy, xx = np.mgrid[:200, :200]
    disc = np.hypot(xx - 100, yy - 100) * .5 < 3
    check(np.all(stopped[disc] == 5) and np.array_equal(stopped[~disc], background[~disc]),
          "detector beamstop is round, with no arm outside the disc")

    # 6: the noise is counting noise: about the counts without noise, every pixel
    # scatters as a Poisson number of that mean, on its own.
    p = os.path.join(tmp, "mean.npy")
    args = ("--pixels", "150", "--osc", "10", "--no-beamstop")
    run(tmp, "nacl", "--no-noise", *args, "--out", p)
    mean = np.load(p)
    z = []
    for seed in range(1, 9):
        p = os.path.join(tmp, "noise.npy")
        run(tmp, "nacl", "--seed", str(seed), *args, "--out", p)
        counts = np.load(p)
        if seed == 1:
            check(np.all(counts == np.round(counts)) and counts.min() >= 0, "noisy counts are whole numbers")
        z.append((counts - mean) / np.sqrt(mean))
    z = np.array(z)
    n = z.size
    # expected values and standard deviations of the averages, from Poisson's moments
    check(abs(z.mean()) < 4 / math.sqrt(n), "noise: the average is the count without noise", z.mean())
    check(abs((z ** 2).mean() - 1) < 4 * math.sqrt((2 + 1 / mean).mean() / n),
          "noise: the variance is the count", (z ** 2).mean())
    skew, by = (z ** 3).mean(), (mean ** -.5).mean()
    check(abs(skew - by) < 4 * math.sqrt((15 + 25 / mean + 1 / mean ** 2 - 1 / mean).mean() / n),
          "noise: skewed as a Poisson number", (skew, by))
    check(max(abs((z[:, :, 1:] * z[:, :, :-1]).mean()), abs((z[:, 1:] * z[:, :-1]).mean()),
              abs((z[1:] * z[:-1]).mean())) < 4.5 / math.sqrt(n * 7 / 8),
          "noise: neighbouring pixels and successive seeds are independent")

    # 7: --orient random:SEED
    csvs = []
    for seed in (7, 7, 8):
        p = os.path.join(tmp, "orient.csv")
        run(tmp, "nacl", "--orient", "random:%d" % seed, "--no-noise", "--pixels", "50", "--out", p)
        with open(p) as f:
            csvs.append(f.read())
    check(csvs[0] == csvs[1] and csvs[0].count("\n") > 1, "random orientation: same seed, same spots")
    check(csvs[0] != csvs[2], "random orientation: another seed, other spots")
    many = 4000
    U = np.array([ecce_xrd.orientation_matrix("random:%d" % seed) for seed in range(many)])
    check(np.allclose(U @ U.transpose(0, 2, 1), np.eye(3), atol=1e-12) and np.allclose(np.linalg.det(U), 1),
          "random orientations are rotations")
    # uniform over all rotations: <U> = 0, <U_ij^2> = 1/3 (each element is uniform in
    # -1..1), and the rotation angle w has the distribution (w - sin w) / pi
    check(np.abs(U.mean(axis=0)).max() < 4.5 / math.sqrt(3 * many), "random orientations: no preferred direction",
          U.mean(axis=0))
    check(np.abs((U ** 2).mean(axis=0) - 1 / 3).max() < 4.5 * math.sqrt(4 / 45 / many),
          "random orientations: every direction as often", (U ** 2).mean(axis=0))
    w = np.sort(np.arccos(np.clip((np.trace(U, axis1=1, axis2=2) - 1) / 2, -1, 1)))
    off = np.abs((w - np.sin(w)) / math.pi - (np.arange(many) + .5) / many).max()
    check(off < 1.95 / math.sqrt(many), "random orientations: rotation angles as for a uniform choice", off)

    print("%d failure(s)" % len(failures))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
