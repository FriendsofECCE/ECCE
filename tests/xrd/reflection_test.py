#!/usr/bin/env python3
"""ecce-xrd reflection: one reflection step by step (#992).

    tests/xrd/reflection_test.py

 1. d, 2 theta and F of NaCl, KCl, quartz and diamond against closed formulas
    worked out here, with the form factors of gemmi where it is installed.
 2. The sum over the atoms is the F of the powder table; so are m and I.
 3. "Systematically absent" is said for the reflections gemmi's space-group
    tables forbid, and for no others, in ten space groups.
 4. The text and --json of the command.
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
try:
    import gemmi
except ImportError:
    gemmi = None
import xrd_arrays as xrd  # noqa: E402

CIF = os.path.join(ROOT, "tests", "fixtures", "cif")
TOOL = os.path.join(ROOT, "scripts", "ecce_xrd.py")
LAM = 1.5406
failures = []


def check(ok, what, detail=""):
    print(("ok   " if ok else "FAIL ") + what + ("" if ok else "   " + str(detail)))
    if not ok:
        failures.append(what)


def near(x, y, tol):
    return abs(x - y) <= tol


def f_atom(element, s):
    if gemmi:
        return gemmi.Element(element).it92.calculate_sf(s * s)
    return float(xrd.form_factor(element, s))


def closed_forms():
    fcc = [(0, 0, 0), (.5, .5, 0), (.5, 0, .5), (0, .5, .5)]
    for name, metal in (("nacl", "Na"), ("kcl", "K")):
        lat, sym, frac, occ = xrd.read_periodic(os.path.join(CIF, name + ".cif"))
        a = np.linalg.norm(lat[0])
        for hkl in ((1, 1, 1), (2, 0, 0), (2, 2, 0), (-3, 1, 1)):
            r = xrd.reflection_steps(lat, sym, frac, occ, hkl, LAM)
            d = a / math.sqrt(sum(v * v for v in hkl))
            s = 1 / (2 * d)
            sign = 1 if hkl[0] % 2 == 0 else -1      # all even: in step; all odd: against
            want = 4 * (f_atom(metal, s) + sign * f_atom("Cl", s))
            what = "%s %s" % (name, hkl)
            check(near(r["d"], d, 1e-6), what + " d", (r["d"], d))
            check(near(r["two_theta"], 2 * math.degrees(math.asin(LAM / (2 * d))), 1e-6), what + " 2 theta")
            check(near(r["F"], abs(want), 0.02), what + " |F| = 4(f +- f)", (r["F"], want))
            check(near(r["Bsum"], 0, 1e-6) and r["centre_at_origin"], what + " B is zero")
        r = xrd.reflection_steps(lat, sym, frac, occ, (1, 1, 0), LAM)
        check(r["absent"] and "face-centred" in (r["reason"] or ""), name + " 110 absent, face-centred", r["reason"])
    # diamond, origin on an atom: F = 4 f (1 + i^(h+k+l)) for unmixed indices
    a = 3.567
    frac = np.array(fcc + [tuple(x + .25 for x in p) for p in fcc])
    dia = (np.eye(3) * a, ["C"] * 8, frac, np.ones(8))
    for hkl in ((1, 1, 1), (2, 2, 0), (3, 1, 1), (4, 0, 0)):
        r = xrd.reflection_steps(*dia, hkl, LAM)
        f = f_atom("C", math.sqrt(sum(v * v for v in hkl)) / (2 * a))
        want = 4 * f * (1 + 1j ** sum(hkl))
        check(near(r["A"], want.real, 0.01) and near(r["Bsum"], want.imag, 0.01),
              "diamond %s A and B" % (hkl,), (r["A"], r["Bsum"], want))
    r = xrd.reflection_steps(*dia, (2, 0, 0), LAM)
    check("glide plane" in (r["reason"] or ""), "diamond 200: the glide plane", r["reason"])
    r = xrd.reflection_steps(*dia, (2, 2, 2), LAM)
    check(r["absent"] and r["reason"] is None, "diamond 222: no symmetry operation forbids it", r["reason"])
    r = xrd.reflection_steps(*dia, (3, 3, 3), LAM)
    check(r["multiplicity"] == 32 and r["same_F"] == 32, "333 and 511 share a line", r["multiplicity"])
    r = xrd.reflection_steps(*dia, (6, 6, 6), LAM)
    check(r["two_theta"] is None and "too long" in xrd.reflection_text(r), "666 is out of reach of Cu")


def quartz():
    lat, sym, frac, occ = xrd.read_periodic(os.path.join(CIF, "quartz.cif"))
    a, c = np.linalg.norm(lat[0]), np.linalg.norm(lat[2])
    for hkl in ((1, 0, 0), (1, 0, 1), (0, 1, 1), (1, 1, -2)):
        h, k, l = hkl
        r = xrd.reflection_steps(lat, sym, frac, occ, hkl, LAM)
        d = 1 / math.sqrt(4 / 3 * (h * h + h * k + k * k) / a ** 2 + l * l / c ** 2)
        check(near(r["d"], d, 1e-5), "quartz %s d" % (hkl,), (r["d"], d))
        total = sum(f_atom(e, 1 / (2 * d)) * complex(math.cos(p), math.sin(p)) for e, p in
                    ((e, 2 * math.pi * (h * x + k * y + l * z)) for e, (x, y, z) in zip(sym, frac)))
        check(near(r["F"], abs(total), 0.02), "quartz %s |F|" % (hkl,), (r["F"], abs(total)))
    r = xrd.reflection_steps(lat, sym, frac, occ, (0, 0, 1), LAM)
    check("3-fold screw axis" in (r["reason"] or ""), "quartz 001: the screw axis", r["reason"])
    r = xrd.reflection_steps(lat, sym, frac, occ, (1, 0, 1), LAM)
    check(r["multiplicity"] == 12 and r["same_F"] == 6, "quartz 101 and 011: one line, two |F|")
    for B in (0.0, 1.5):
        p = xrd.powder_reflections(lat, sym, frac, occ, LAM, bfactor=B)
        for i in range(0, len(p["d"]), 3):
            r = xrd.reflection_steps(lat, sym, frac, occ, p["hkl"][i], LAM, B)
            if not (r["multiplicity"] == p["mult"][i] and near(r["I"], p["I"][i], 1e-6 * p["I"].max())
                    and near(r["two_theta"], p["tt"][i], 1e-3)):
                check(False, "the powder table's line %s" % p["hkl"][i], (r["I"], p["I"][i]))
                break
        else:
            check(True, "the powder table's m, 2 theta and I, B = %g" % B)


def absences():
    if not gemmi:
        print("skip absences: gemmi is not installed")
        return
    cells = {"P 21/c": (6.1, 7.3, 8.9, 90, 104, 90), "C 2/c": (9.1, 7.3, 8.2, 90, 101, 90),
             "P 21 21 21": (5.2, 7.1, 9.3, 90, 90, 90), "P n m a": (8.2, 5.1, 6.7, 90, 90, 90),
             "I 41/a m d": (5.1, 5.1, 9.7, 90, 90, 90), "P 32 2 1": (4.9, 4.9, 5.4, 90, 90, 120),
             "P 63/m m c": (3.9, 3.9, 6.3, 90, 90, 120), "R -3 c:H": (4.8, 4.8, 13.0, 90, 90, 120),
             "F d -3 m:2": (8.1, 8.1, 8.1, 90, 90, 90), "P -1": (5.1, 6.2, 7.3, 81, 97, 104)}
    x0 = np.array([0.137, 0.061, 0.219])
    for name, cell in cells.items():
        ops = gemmi.SpaceGroup(name).operations()
        frac = np.array([np.array(op.apply_to_xyz(list(x0))) % 1.0 for op in ops])
        lat = xrd.cell_vectors(*cell)
        sym, occ = ["C"] * len(frac), np.ones(len(frac))
        wrong, count = [], 0
        for hkl in np.ndindex(4, 4, 5):
            hkl = (hkl[0] - 1, hkl[1], hkl[2])
            if hkl == (0, 0, 0):
                continue
            want = ops.is_systematically_absent(list(hkl))
            if want or sum(hkl) % 3 == 0:
                count += want
                if (xrd.absence_reason(lat, sym, frac, occ, hkl) is not None) != want:
                    wrong.append(hkl)
        check(not wrong and (count > 0 or name == "P -1"), "%s: %d absences as in the tables" % (name, count), wrong[:5])


def command():
    nacl = os.path.join(CIF, "nacl.cif")

    def run(*args):
        return subprocess.run([sys.executable, TOOL, "reflection"] + list(args), capture_output=True,
                              encoding="utf-8", timeout=120)
    p = run(nacl, "1", "-1", "1", "--source", "mo")
    check(p.returncode == 0 and "Bragg" in p.stdout and "0.70930" in p.stdout and "|F|²" in p.stdout,
          "text output, negative index, Mo", p.stderr)
    p = run(nacl, "2", "0", "0", "--json")
    check(json.loads(p.stdout)["multiplicity"] == 6, "--json")
    check(run(nacl, "0", "0", "0").returncode == 1, "0 0 0 is refused")
    # as the Builder writes a structure: no space group, a lattice in the comment
    with tempfile.TemporaryDirectory() as tmp:
        lat, sym, frac, _ = xrd.read_periodic(nacl)
        path = os.path.join(tmp, "s.xyz")
        with open(path, "w") as f:
            f.write('%d\nLattice="%s"\n' % (len(sym), " ".join("%.6f" % v for v in lat.ravel())))
            for e, x in zip(sym, frac @ lat):
                f.write("%s %.5f %.5f %.5f\n" % ((e,) + tuple(x)))
        check("face-centred" in run(path, "1", "0", "0").stdout, "an .xyz with a lattice")


closed_forms()
quartz()
absences()
command()
print("%d failure(s)" % len(failures))
sys.exit(1 if failures else 0)
