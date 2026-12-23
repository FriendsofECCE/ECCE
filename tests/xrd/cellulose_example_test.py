#!/usr/bin/env python3
"""The cellulose Ibeta example of the Diffraction topic (#1016).

    tests/xrd/cellulose_example_test.py

Structure: COD 4114995 (Nishiyama, Langan and Chanzy, J. Am. Chem. Soc. 124,
9074 (2002)), kept in tests/fixtures/cif.  Checks the stored input (84 atoms:
C24 H40 O20, the cell of the CIF) and that the program's powder lines agree
with the monoclinic d-spacing formula and with a plain Z-weighted structure
factor: 200 is the strongest line, 1-10 and 110 follow near 15 and 17 degrees.
Exit 77 (skip) without numpy.
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(ROOT, "scripts"))
sys.path.insert(0, os.path.join(ROOT, "tools", "examples"))
try:
    import numpy as np
except ImportError:
    sys.exit(77)
import ecce_xrd as xrd  # noqa: E402
import make_diffraction as md  # noqa: E402

FAIL = []


def check(ok, what):
    print(("ok   " if ok else "FAIL ") + what)
    if not ok:
        FAIL.append(what)


lat, sym, frac = md.cellulose_cif()
check(sorted(set(sym)) == ["C", "H", "O"] and len(sym) == 84, "84 atoms, C H O only: %d" % len(sym))
check([sym.count(e) for e in "CHO"] == [24, 40, 20], "C24 H40 O20")
a, b, c, g = 7.784, 8.201, 10.380, math.radians(96.55)
check(abs(np.linalg.norm(lat[0]) - a) < 1e-6 and abs(np.linalg.norm(lat[1]) - b) < 1e-6
      and abs(np.linalg.norm(lat[2]) - c) < 1e-6, "cell lengths of the CIF")
L = xrd.CU_KA1


def d_mono(h, k, l):
    return 1 / math.sqrt((h * h / a ** 2 + k * k / b ** 2 - 2 * h * k * math.cos(g) / (a * b))
                         / math.sin(g) ** 2 + l * l / c ** 2)


r = xrd.powder_reflections(lat, sym, frac, np.ones(len(sym)), tt_max=30)
line = {tuple(int(v) for v in h): i for i, h in enumerate(r["hkl"])}
Z = np.array([{"C": 6, "O": 8, "H": 1}[s] for s in sym])
ind = {}
for hkl in ((2, 0, 0), (1, -1, 0), (1, 1, 0)):
    i = line.get(hkl, line.get(tuple(-v for v in hkl)))
    dd = d_mono(*hkl)
    tt = 2 * math.degrees(math.asin(L / 2 / dd))
    check(i is not None and abs(r["tt"][i] - tt) < 0.01, "%s at %.2f degrees (d %.3f)" % (hkl, tt, dd))
    F = abs((Z * np.exp(2j * np.pi * (frac @ np.array(hkl)))).sum())
    th = math.radians(tt / 2)
    ind[hkl] = F * F * (1 + math.cos(2 * th) ** 2) / (math.sin(th) ** 2 * math.cos(th))
top = int(np.argmax(r["I"]))
check(tuple(int(v) for v in r["hkl"][top]) in ((2, 0, 0), (-2, 0, 0)), "200 is the strongest line")
for hkl in ((1, -1, 0), (1, 1, 0)):
    i = line.get(hkl, line.get(tuple(-v for v in hkl)))
    check(abs(r["I"][i] / r["I"][top] - ind[hkl] / ind[(2, 0, 0)]) < 0.06,
          "%s relative intensity %.2f against %.2f (Z-weighted)" % (
              hkl, r["I"][i] / r["I"][top], ind[hkl] / ind[(2, 0, 0)]))
pw = os.path.join(ROOT, "data", "client", "examples", "genchem", "diffraction",
                  "qe-cellulose", "cellulose.pwin")
check(open(pw).read() == md.pwin("cellulose", lat, sym, frac, (3, 3, 2), 400), "stored input is the generator's")
sys.exit(1 if FAIL else 0)
