#!/usr/bin/env python3
"""scripts/ecce_xrd.py fibre patterns against independent oracles (#971).

    tests/xrd/fibre_test.py

 1. The cylindrical average by the Bessel expansion equals the direct average
    of |F|^2 over rotation angles (no Bessel functions in the direct one).
 2. An ideal helix has J_l(2 pi R r)^2 on layer line l (Cochran-Crick-Vand).
 3. Form factors equal gemmi's IT92 (skipped without gemmi).
 4. The sample B-DNA has the known layer lines, a meridional 3.4 A reflection,
    a weak layer line 4 and the X; the alpha-helix its 5.4 A pitch and the
    1.5 A meridional reflection.
Exit 77 (skip) without numpy.
"""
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

LIB = os.path.join(ROOT, "data", "client", "StructureLibrary", "Teaching", "Fibres")
failures = []


def check(ok, what, detail=""):
    print(("ok   " if ok else "FAIL ") + what + ("" if ok else "   " + str(detail)))
    if not ok:
        failures.append(what)
    return ok


def jn_quadrature(n, x, k=20000):
    t = (np.arange(k) + 0.5) * math.pi / k
    return float(np.mean(np.cos(n * t - x * np.sin(t))))


def bruteforce(m, rs, zs, nangles=720, bfactor=0.0):
    """The cylindrical average done directly: |F(S)|^2 of the atoms for S at
    nangles azimuths about the axis, averaged.  No Bessel functions."""
    out = np.zeros((len(rs), len(zs)))
    psi = 2 * np.pi * np.arange(nangles) / nangles
    r, phi, zj = np.array(m.r), np.array(m.phi), np.array(m.z)
    x, y = r * np.cos(phi), r * np.sin(phi)
    for ir, rr in enumerate(rs):
        for iz, zz in enumerate(zs):
            s = 0.5 * math.hypot(rr, zz)
            ph = 2 * np.pi * (rr * (np.cos(psi)[:, None] * x + np.sin(psi)[:, None] * y) + zz * zj)
            f = np.array([xrd.form_factor(el, s) for el in m.symbols]) * math.exp(-bfactor * s * s / 2.0)
            out[ir, iz] = np.mean(np.abs(np.exp(1j * ph) @ f) ** 2)
    return out


def helical_grid(h, rs, zs, bfactor=0.0, length=100.0):
    """The layer lines of a helix, each a Gaussian along Z, on the grid rs x zs."""
    return np.array(xrd.script.numerics(
        "lines", R=rs, Z=zs, B=bfactor, length=length, helix=xrd.script._helix_block(h),
        **h["motif"].blocks())["I"]).reshape(len(rs), len(zs))


def lookup(data, h, r, z):
    """I(R, Z) on R, Z >= 0 with spacing h, bilinear; past the edge the last value."""
    fr = np.clip(np.abs(r) / h, 0, data.shape[0] - 1.000001)
    fz = np.clip(np.abs(z) / h, 0, data.shape[1] - 1.000001)
    i, j = fr.astype(int), fz.astype(int)
    u, v = fr - i, fz - j
    return ((1 - u) * (1 - v) * data[i, j] + u * (1 - v) * data[i + 1, j] +
            (1 - u) * v * data[i, j + 1] + u * v * data[i + 1, j + 1])


def test_average():
    rng = np.random.RandomState(1)
    sym = list(rng.choice(["C", "N", "O", "P", "H"], 40))
    xyz = rng.uniform(-9, 9, (40, 3))
    xyz[:, 2] *= 3
    m = xrd.Model(sym, xyz, axis=[0, 0, 1])
    rs, zs = [0.0, 0.03, 0.11, 0.27, 0.45], [0.0, 0.05, 0.2, 0.37, 0.6]
    a = xrd.intensity_rz(m, rs, zs, bfactor=3.0)
    b = bruteforce(m, rs, zs, 720, bfactor=3.0)
    worst = float(np.max(np.abs(a - b) / np.maximum(b, 1e-9 * b.max())))
    check(worst < 1e-6, "Bessel average equals the direct psi average (worst relative %.1e)" % worst, worst)
    x = np.array([0.0, 0.3, 7.5, 31.0])
    t = np.array(xrd.script.numerics("bessel", x=x, nmax=40)["J"]).reshape(len(x), -1)
    # The sums take each order -n together with n, as J_-n = (-1)^n J_n: held to
    # the integral as well, in the order 0..40, -40..-1.
    t = np.hstack([t, t[:, :0:-1] * (-1.0) ** np.arange(40, 0, -1)])
    ref = np.array([[jn_quadrature(n, v) for n in list(range(0, 41)) + list(range(-40, 0))]
                    for v in x])
    err = float(np.abs(t - ref).max())
    check(err < 1e-9, "Bessel table equals the integral definition (max error %.1e)" % err, err)
    try:
        from scipy.special import jv
        err = max(abs(t[i, n] - jv(n, x[i])) for i in range(4) for n in range(41))
        check(err < 1e-12, "Bessel table equals scipy.special.jv (%.1e)" % err, err)
    except ImportError:
        print("skip scipy.special.jv comparison (scipy absent)")


def test_ideal_helix():
    r, pitch, turns, per = 7.0, 34.0, 30, 60
    k = np.arange(turns * per)
    z = k * pitch / per
    phi = 2 * np.pi * k / per
    xyz = np.stack([r * np.cos(phi), r * np.sin(phi), z], axis=1)
    m = xrd.Model(["C"] * len(k), xyz, axis=[0, 0, 1])
    rs = np.linspace(0.01, 0.5, 40)
    worst = 0.0
    for l in range(1, 7):
        zl = l / pitch
        i = xrd.intensity_rz(m, rs, [zl])[:, 0]
        f = xrd.form_factor("C", 0.5 * np.hypot(rs, zl))
        expect = np.array([jn_quadrature(l, 2 * math.pi * R * r) ** 2 for R in rs])
        got = i / (f * f * len(k) ** 2)
        worst = max(worst, float(np.abs(got - expect).max()))
    check(worst < 1e-8, "ideal helix: layer lines l=1..6 are J_l(2 pi R r)^2 (max abs error %.1e)" % worst, worst)
    off = xrd.intensity_rz(m, [0.2], [0.5 / pitch, 1.5 / pitch])[0]
    check(off.max() < 1e-4 * xrd.intensity_rz(m, [0.2], [1 / pitch])[0, 0],
          "ideal helix: nothing between the layer lines", off)


def test_helical_transform():
    # A one-atom screw unit has an analytic line weight and independent repeat sum.
    radius, rise, units, turns = 4., 1.5, 18, 5
    motif = xrd.Model(["C"], [[radius, 0, 0]], axis=[0, 0, 1])
    motif.r, motif.phi, motif.z = np.array([radius]), np.array([0.]), np.array([0.])
    h = {"motif": motif, "rise": rise, "repeat": units * rise,
         "units": units, "turns": turns, "weight": units}
    rs, ls = np.array([0., .05, .13, .27]), np.array([1, 5, 10, 18])
    got = xrd.helical_lines(h, rs, ls)
    expect = np.zeros_like(got)
    for ir, rr in enumerate(rs):
        for il, l in enumerate(ls):
            f = float(xrd.form_factor("C", .5 * math.hypot(rr, l / h["repeat"])))
            expect[ir, il] = units ** 2 * f ** 2 * sum(
                jn_quadrature(n, 2 * math.pi * rr * radius) ** 2
                for n in range(-35, 36) if (l - turns * n) % units == 0)
    check(np.allclose(got, expect, rtol=1e-9, atol=1e-8),
          "helical lines match quadrature Bessel oracle, including selection rule")
    k = np.arange(units)
    xyz = np.stack([radius * np.cos(2 * np.pi * turns * k / units),
                    radius * np.sin(2 * np.pi * turns * k / units), k * rise], axis=1)
    direct = bruteforce(xrd.Model(["C"] * units, xyz, axis=[0, 0, 1]),
                                       rs, ls / h["repeat"])
    check(np.allclose(got, direct, rtol=1e-9, atol=1e-8),
          "allowed-order transform equals direct angular average of one complete repeat")
    zz = np.arange(0, .12, .0001)
    grid = helical_grid(h, [.13], zz, length=300)[0]
    centre = 1 / h["repeat"]
    sigma = 1 / (2.354820045 * 300)
    sel = abs(zz - centre) < 4 * sigma
    analytic = got[2, 0] * np.exp(-.5 * ((zz[sel] - centre) / sigma) ** 2) / (math.sqrt(2 * math.pi) * sigma)
    check(np.allclose(grid[sel], analytic, rtol=1e-9),
          "finite length produces a Gaussian line with no side fringes")
    check(grid[np.argmin(abs(zz - .5 * centre))] < grid.max() * 1e-10,
          "no finite-model leakage halfway between helical lines")
    s, p = xrd.read_structure(os.path.join(LIB, "Alpha-helix_polyAla.mvm"))
    m = xrd.Model(s, p)
    fit = xrd.helical_repeat(m)
    check(fit["units"] == 18 and fit["turns"] == 5 and abs(fit["repeat"] / 5 - 5.4) < .03,
          "alpha screw fit: 18 residues / 5 turns, 5.4 A pitch")
    a = .73
    rot = xrd.rotation([1, 2, 3], math.degrees(a))
    moved = xrd.helical_repeat(xrd.Model(s, p @ rot.T + [21, -12, 7]))
    check(abs(fit["repeat"] - moved["repeat"]) < 1e-8 and
          np.allclose(xrd.helical_lines(fit, rs, ls), xrd.helical_lines(moved, rs, ls), rtol=1e-8),
          "repeat and intensity invariant under rigid rotation and translation")
    bad = xrd.Model(["C"] * 10, np.random.RandomState(7).normal(size=(10, 3)))
    try:
        xrd.helical_repeat(bad)
        check(False, "unrecognized model refuses forced helical mode")
    except ValueError:
        check(True, "unrecognized model refuses forced helical mode")
    pat = xrd.fibre_pattern(bad, pixels=20, misalignment=0)
    check(pat["helix"] is None, "auto retains the finite sum for non-helical fibres")


def test_form_factors():
    z = {"H": 1, "C": 6, "N": 7, "O": 8, "Na": 11, "Mg": 12, "P": 15, "S": 16, "Cl": 17,
         "K": 19, "Ca": 20, "Fe": 26, "Zn": 30}
    bad = [e for e, n in z.items() if abs(xrd.form_factor(e, 0.0) - n) > 0.02]
    check(not bad, "f(0) equals Z for every tabulated element", bad)
    try:
        import gemmi
    except ImportError:
        print("skip gemmi comparison (gemmi absent)")
        return
    worst = 0.0
    for e in z:
        for s in np.linspace(0, 1.0, 11):
            ref = gemmi.Element(e).it92.calculate_sf(s * s)
            worst = max(worst, abs(float(xrd.form_factor(e, s)) - ref))
    check(worst < 1e-3, "form factors equal gemmi's IT92 (max difference %.1e)" % worst, worst)


def layer(m, l, pitch, rs):
    h = xrd.helical_repeat(m)
    return xrd.helical_lines(h, rs, [l], bfactor=20)[:, 0]


def test_bdna():
    path = os.path.join(LIB, "B-DNA_20bp.mvm")
    if not os.path.exists(path):
        check(False, "sample B-DNA is installed", path)
        return
    sym, xyz = xrd.read_structure(path)
    m = xrd.Model(sym, xyz)
    h = xrd.helical_repeat(m)
    pitch = h["repeat"]
    check(h["units"] == 10 and h["turns"] == 1 and abs(h["rise"] - 3.39) < 0.03,
          "B-DNA screw fit: 10 bp/turn, rise near 3.39 A", h["rise"])
    zs = np.arange(0.0, 0.34, 0.001)
    rs = np.arange(0.0, 0.40, 0.005)
    g = helical_grid(xrd.helical_repeat(m), rs, zs, bfactor=20, length=300)
    prof = (g * np.maximum(rs, 0.005)[:, None]).sum(axis=0)
    # layer lines: local maxima of the R-weighted profile (parabolic refinement)
    peaks = []
    for i in range(1, len(zs) - 1):
        if prof[i] > prof[i - 1] and prof[i] >= prof[i + 1] and zs[i] > 0.02:
            d = 0.5 * (prof[i - 1] - prof[i + 1]) / (prof[i - 1] - 2 * prof[i] + prof[i + 1])
            peaks.append(zs[i] + d * 0.001)
    found = {l: min(peaks, key=lambda p: abs(p - l / pitch)) for l in (2, 3, 5, 6, 7, 8, 9, 10)}
    off = {l: found[l] * pitch / l - 1 for l in found}
    check(all(abs(v) < 0.02 for v in off.values()),
          "layer lines at l/34 A^-1 within 2 percent (relative offsets %s)"
          % {l: round(v, 4) for l, v in off.items()}, off)
    mer = g[0]
    sel = zs > 0.1
    zbest = zs[sel][np.argmax(mer[sel])]
    check(abs(zbest - 10 / pitch) < 0.008,
          "strongest meridional reflection beyond Z=0.1 is layer line 10 (Z=%.4f, 10/34=%.4f)" % (zbest, 10 / pitch), zbest)
    rr = np.arange(0.005, 0.5, 0.005)
    tot = {l: float((layer(m, l, pitch, rr) * rr).sum()) for l in (3, 4, 5)}
    check(tot[4] < tot[3] and tot[4] < tot[5],
          "layer line 4 is weak against 3 and 5 (%s)" % {k: "%.3g" % v for k, v in tot.items()}, tot)
    heights = xrd.helical_lines(h, rr, [3, 4, 5], bfactor=20).max(axis=0)
    check(heights[1] < 0.1 * heights[0] and heights[1] < 0.3 * heights[2],
          "fourth-layer spots strongly suppressed against third and fifth", heights)
    rmax = {}
    for l in (1, 2, 3):
        rr = np.arange(0.01, 0.30, 0.005)
        rmax[l] = float(rr[np.argmax(layer(m, l, pitch, rr))])
    check(rmax[1] < rmax[2] < rmax[3],
          "the X: the maxima of layer lines 1-3 move outward (%s)" % rmax, rmax)


def test_helix():
    path = os.path.join(LIB, "Alpha-helix_polyAla.mvm")
    if not os.path.exists(path):
        check(False, "sample alpha-helix is installed", path)
        return
    sym, xyz = xrd.read_structure(path)
    m = xrd.Model(sym, xyz)
    nit = [i for i, s in enumerate(sym) if s == "N"]
    zn = np.array(m.z)[nit]
    ph = np.unwrap(np.array(m.phi)[nit])
    rise = abs(float(np.polyfit(np.arange(len(nit)), zn, 1)[0]))
    turn = abs(float(np.polyfit(np.arange(len(nit)), ph, 1)[0]))
    pitch = rise * 2 * math.pi / turn
    check(abs(rise - 1.5) < 0.1 and abs(pitch - 5.4) < 0.15,
          "model rise %.2f A, pitch %.2f A" % (rise, pitch), (rise, pitch))
    zs = np.arange(0.0, 0.85, 0.0025)
    rs = np.arange(0.0, 0.5, 0.005)
    g = helical_grid(xrd.helical_repeat(m), rs, zs, bfactor=20, length=300)
    prof = (g * np.maximum(rs, 0.005)[:, None]).sum(axis=0)
    peaks = [zs[i] for i in range(1, len(zs) - 1)
             if prof[i] > prof[i - 1] and prof[i] >= prof[i + 1] and zs[i] > 0.1]
    check(any(abs(p - 1 / 5.4) < 0.01 for p in peaks),
          "layer line at 1/5.4 A^-1 (peaks %s)" % np.round(peaks, 3), peaks)
    sel = zs > 0.5
    zb = zs[sel][np.argmax(g[0][sel])]
    check(abs(zb - 1 / 1.5) < 0.03, "meridional reflection near 1/1.5 A^-1 (Z=%.3f)" % zb, zb)


def test_pattern_values():
    """The pattern point by point as the plain sums gave it (no quadrant
    mirroring, no selection of orders), so a faster loop cannot change it."""
    small = os.path.join(os.path.dirname(os.path.dirname(LIB)), "Small_organic_molecules",
                         "Hydrocarbons", "Ethene.mvm")
    at = ((3, 5), (12, 20), (20, 33), (30, 8), (38, 40))
    stored = (
        ("ethene", small, (
            ({}, (2.768042423, 79.98634049, 84.25949625, 25.97944178, 2.445405735)),
            ({"tilt": 12.0}, (5.189601583, 86.48361761, 84.07404305, 23.04254691, 1.498540843)),
            ({"map_kind": "rz"}, (.6715539053, 41.86979234, 47.39243742, 6.217365922, .3422473539)))),
        ("alpha helix", os.path.join(LIB, "Alpha-helix_polyAla.mvm"), (
            ({}, (16550.86305, .1552714143, 60892.56729, 39201.42845, 15518.35912)),
            ({"tilt": 12.0}, (13430.80943, 5.081862178, 59528.3504, 36025.77375, 15582.79056)),
            ({"map_kind": "rz"}, (2945.681835, 17184.57383, 54380.66846, 12520.02908, 1383.06463)))))
    for name, path, cases in stored:
        m = xrd.Model(*xrd.read_structure(path))
        for kw, want in cases:
            pat = xrd.fibre_pattern(m, pixels=41, **kw)["I"].reshape(41, 41)
            got = [pat[k] for k in at]
            err = float(np.max(np.abs(np.array(got) / want - 1)))
            check(err < 1e-7, "%s %s: stored pattern values (worst relative %.1e)" % (name, kw or "film", err), got)
    # The smeared pattern against the plain lookup in the same grid.  In the corners
    # of an (R, Z) map the turned points lie past the grid edge.
    m, n, h, top = xrd.Model(*xrd.read_structure(small)), 41, .01, .4
    pat = xrd.fibre_pattern(m, pixels=n, map_kind="rz", rmax=top, zmax=top, length=0, step=h, transform="finite")
    r, z = pat["R"], pat["Z"]
    k = np.arange(math.ceil(top / h) + 2) * h
    grid = xrd.intensity_rz(m, k, k, bfactor=20.0)
    sig = math.radians(8.0)
    count = max(31, math.ceil(12 * sig * np.hypot(r, z).max() / h) + 1)
    turn = np.linspace(-3 * sig, 3 * sig, count)
    w = np.exp(-.5 * (turn / sig) ** 2)
    s, a = np.hypot(r, z), np.arctan2(r, z)
    check((s * np.cos(a + turn[0])).max() > k[-1], "some of the turned points lie past the grid edge")
    plain = sum(wk * lookup(grid, h, s * np.sin(a + t), s * np.cos(a + t)) for t, wk in zip(turn, w / w.sum()))
    check(np.allclose(pat["I"], plain, rtol=1e-10),
          "smeared pattern equals the plain sum of lookups, also past the grid edge")
    pat = xrd.fibre_pattern(xrd.Model(*xrd.read_structure(small)), pixels=40)["I"]
    check(pat.size == 40 * 40, "one value for each pixel")
    pat = pat.reshape(40, 40)
    check(np.array_equal(pat, pat[::-1, ::-1]), "even pixel count mirrored whole")


def test_cli():
    with tempfile.TemporaryDirectory() as d:
        png, csv = os.path.join(d, "p.png"), os.path.join(d, "p.csv")
        src = os.path.join(LIB, "Alpha-helix_polyAla.mvm")
        cmd = [sys.executable, os.path.join(ROOT, "scripts", "ecce_xrd.py"), "fibre", src,
               "--pixels", "120", "--out", png, "--out", csv, "--json"]
        r = subprocess.run(cmd, capture_output=True, text=True)
        import json
        info = json.loads(r.stdout) if r.returncode == 0 else {}
        check(info.get("transform") == "helical" and info.get("helix", {}).get("units") == 18,
              "CLI auto reports the fitted helical repeat", r.stderr[-300:])
        check(r.returncode == 0 and open(png, "rb").read(8) == b"\x89PNG\r\n\x1a\n" and
              len(open(csv).read().splitlines()) == 120 * 120 + 1,
              "CLI writes the PNG and the CSV", r.stderr[-300:])
        r = subprocess.run(cmd[:4] + ["--select", "999999"], capture_output=True, text=True)
        check(r.returncode == 1 and "error:" in r.stderr, "a bad selection is an error, not a traceback")


def main():
    test_average()
    test_ideal_helix()
    test_helical_transform()
    test_form_factors()
    test_bdna()
    test_helix()
    test_pattern_values()
    test_cli()
    print("FAIL: %s" % ", ".join(failures) if failures else "PASS: xrd fibre")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
