#!/usr/bin/env python3
"""ecce-xrd powder: peak shape, preferred orientation, divergence slit (#992).

    tests/xrd/shape_test.py

 1. March-Dollase: r = 1 changes nothing; its mean over the sphere is 1; the
    {100} line of a cubic cell with the direction 001 follows the closed form
    (2 r^-3 + 4 r^(3/2)) / 6 from the six equivalent planes.
 2. Slit factor: 1 above the overflow angle, sin(theta)/sin(theta_c) below,
    automatic slit proportional to sin(theta); "none" changes nothing.
 3. Peak area is independent of FWHM and eta with --keep-area, and the
    default pattern is the same with or without the options at their defaults.
 4. CLI options and their errors.
Exit 77 (skip) without numpy.
"""
import json
import math
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(ROOT, "scripts"))
try:
    import numpy as np
except ImportError:
    print("SKIP: numpy is not installed")
    sys.exit(77)
import xrd_arrays as xrd  # noqa: E402

CIF = os.path.join(ROOT, "tests", "fixtures", "cif", "nacl.cif")
TOOL = os.path.join(ROOT, "scripts", "ecce_xrd.py")
failures = []


def area_of(y, x):
    return float(np.sum((y[1:] + y[:-1]) * np.diff(x)) / 2)


def check(ok, what, detail=""):
    print(("ok   " if ok else "FAIL ") + what + ("" if ok else "   " + str(detail)))
    if not ok:
        failures.append(what)


def cli(*args):
    p = subprocess.run([sys.executable, TOOL, "powder", *args], capture_output=True, text=True)
    return p.returncode, p.stdout, p.stderr


def cubic(tmp):
    path = os.path.join(tmp, "sc.cif")
    with open(path, "w") as f:
        f.write("data_sc\n_cell_length_a 3\n_cell_length_b 3\n_cell_length_c 3\n"
                "_cell_angle_alpha 90\n_cell_angle_beta 90\n_cell_angle_gamma 90\n"
                "loop_\n_atom_site_label\n_atom_site_fract_x\n_atom_site_fract_y\n"
                "_atom_site_fract_z\nCu 0 0 0\n")
    return path


def test_march_dollase(tmp):
    c = np.linspace(-1, 1, 200001)
    for r in (0.5, 0.8, 1.0, 2.5):
        mean = area_of(xrd.march_dollase(c, r), c) / 2
        check(abs(mean - 1) < 1e-6, "March-Dollase integrates to 1 over the sphere, r = %g" % r, mean)
    check(np.allclose(xrd.march_dollase(c, 1.0), 1.0), "r = 1: P = 1 at every angle")
    lat, sym, frac, occ = xrd.read_periodic(cubic(tmp))
    base = xrd.powder_reflections(lat, sym, frac, occ)
    same = xrd.powder_reflections(lat, sym, frac, occ, pref=(0, 0, 1), pref_r=1.0)
    check(np.array_equal(base["I_rel"], same["I_rel"]), "r = 1 leaves every intensity unchanged")
    r = 0.5
    po = xrd.powder_reflections(lat, sym, frac, occ, pref=(0, 0, 1), pref_r=r)
    want = (2 * r ** -3 + 4 * r ** 1.5) / 6
    got = (po["I"][0] / base["I"][0])
    check(abs(got - want) < 1e-9, "{100} of a cubic cell: six planes averaged (%.6f vs %.6f)" % (got, want))
    # The average of P over the six {100} directions of a cubic cell is not 1 for
    # one line, but the lines together keep the sum rule: the mean over all
    # planes of the same line set stays near 1 for the full sphere.
    check(po["mult"][0] == 6 and po["F"][0] == base["F"][0], "multiplicity and F are untouched")
    try:
        xrd.powder_reflections(lat, sym, frac, occ, pref=(0, 0, 1), pref_r=-1)
        check(False, "negative r is refused")
    except ValueError:
        check(True, "negative r is refused")


def test_slit():
    tt = np.array([2.0, 5.0, 10.0, 40.0, 90.0])
    R, L, phi = 240.0, 20.0, 0.5
    tc = 2 * math.degrees(math.asin(R * math.radians(phi) / L))
    f = xrd.slit_factor(tt, "fixed", L, R, phi)
    check(np.all(f[tt > tc] == 1.0), "fixed slit: factor 1 above the overflow angle (2theta_c = %.2f)" % tc)
    s = np.sin(np.radians(tt) / 2)
    sc = R * math.radians(phi) / L
    check(np.allclose(f[tt < tc], s[tt < tc] / sc), "fixed slit: sin(theta)/sin(theta_c) below it")
    check(np.isclose(xrd.slit_factor(tc, "fixed", L, R, phi), 1.0), "fixed slit: continuous at the overflow angle")
    check(np.allclose(xrd.slit_factor(tt, "auto"), s), "automatic slit: proportional to sin(theta)")
    check(np.all(xrd.slit_factor(tt, "none") == 1.0), "no slit: factor 1")
    check(np.all(xrd.slit_factor(tt, "fixed", 1e6, R, phi) == 1.0) and
          np.all(xrd.slit_factor(tt, "fixed", 1e-3, R, phi) < 1.0),
          "fixed slit: a very long sample never overflows, a very short one always")
    lat, sym, frac, occ = xrd.read_periodic(CIF)
    r = xrd.powder_reflections(lat, sym, frac, occ)
    k = xrd.apply_slit(r, "fixed", L, R, phi)
    hi = r["tt"] > tc
    check(r["I_rel"].max() == 100.0 and k["I_rel"].max() == 100.0, "slit: largest line stays 100")
    plain = xrd.script.powder_reflections(*xrd.script.read_periodic(CIF))
    check(xrd.script.apply_slit(plain, "none") is plain, "slit none returns the same lines")
    if hi.sum() > 1 and (~hi).any():
        ratio = k["I_rel"][hi] / r["I_rel"][hi]
        check(np.allclose(ratio, ratio[0]), "fixed slit: lines above the overflow angle keep their ratios")


def test_area():
    refl = {"tt": np.array([40.0]), "I_rel": np.array([100.0])}
    areas = []
    for w, eta in ((0.05, 0.0), (0.1, 0.5), (0.2, 1.0), (0.3, 0.2)):
        tt, y = xrd.powder_pattern(refl, 20, 60, w, eta, 0.002, keep_area=True)
        areas.append(area_of(y, tt))
    check(max(areas) / min(areas) - 1 < 0.035, "keep-area: area independent of FWHM and eta, to the Lorentzian tail cut at 10 FWHM, 3.2 %% (spread %.4f)" % (max(areas) / min(areas) - 1))
    # Closed form for the Gauss and Lorentz limits: no tails cut for the Gaussian.
    tt, y = xrd.powder_pattern(refl, 30, 50, 0.2, 0.0, 0.0005)
    check(abs(area_of(y, tt) - xrd.peak_area(0.2, 0.0) * 100) < 1e-3, "Gaussian area = FWHM sqrt(pi/ln2)/2")
    tt, y = xrd.powder_pattern(refl, 30, 50, 0.2, 1.0, 0.0005)
    check(abs(area_of(y, tt) / (0.1 * math.pi * 100) - 1) < 0.07, "Lorentzian area = pi FWHM/2 (tails cut at 10 FWHM)")
    t0, y0 = xrd.powder_pattern(refl, 20, 60, 0.1, 0.5, 0.01)
    t1, y1 = xrd.powder_pattern(refl, 20, 60, 0.1, 0.5, 0.01, keep_area=True)
    check(np.allclose(y0, y1, rtol=1e-12), "keep-area at the default shape is the default pattern")
    t2, y2 = xrd.powder_pattern(refl, 20, 60, 0.2, 0.5, 0.01, keep_area=True)
    check(y2.max() < 0.55 * 100, "keep-area: a twice wider peak is half as high (%.1f)" % y2.max())


def test_cli(tmp):
    base_csv, same_csv = os.path.join(tmp, "a.csv"), os.path.join(tmp, "b.csv")
    rc, _, e = cli(CIF, "--out", base_csv)
    rc2, _, e2 = cli(CIF, "--pref", "", "--pref-r", "1", "--slit", "none", "--out", same_csv)
    check(rc == 0 and rc2 == 0 and open(base_csv).read() == open(same_csv).read(),
          "defaults of the new options leave the pattern byte for byte", (e, e2))
    rc, _, e = cli(CIF, "--pref", "1,0,0", "--pref-r", "0.6", "--slit", "fixed", "--out", same_csv, "--json")
    check(rc == 0 and open(base_csv).read() != open(same_csv).read(), "options change the pattern", e)
    rc, out, _ = cli(CIF, "--pref", "1 1 1", "--pref-r", "2", "--json")
    info = json.loads(out)
    check(info["pref"] == [1, 1, 1] and info["pref_r"] == 2.0 and info["slit"] == "none", "json reports them")
    for bad, what in (("--pref", "1,0"), ("--pref", "0,0,0"), ("--pref-r", "-2"), ("--sample-length", "0")):
        extra = ["--slit", "fixed"] if bad == "--sample-length" else (["--pref", "1,0,0"] if bad == "--pref-r" else [])
        rc, _, e = cli(CIF, bad, what, *extra)
        check(rc != 0 and "Traceback" not in e, "refused: %s %s" % (bad, what), e[-120:])
    rc, _, e = cli(CIF, "--slit", "fixed", "--keep-area", "--fwhm", "0.3", "--eta", "0.2", "--out", same_csv)
    check(rc == 0, "all options together", e)


def main():
    with tempfile.TemporaryDirectory() as tmp:
        test_march_dollase(tmp)
        test_slit()
        test_area()
        test_cli(tmp)
    print("%d failure(s)" % len(failures))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
