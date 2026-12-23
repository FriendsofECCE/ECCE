#!/usr/bin/env python3
"""Regenerates data/client/config/IsotopeData.csv (needs python3-periodictable).

Isotopes: those of config/Isotopes.txt.  Masses: periodictable (AME2020).
Abundances: periodictable, except (a) the elements below, where IUPAC/CIAAW
gives a representative composition and periodictable the midpoint of the
natural range, and (b) isotopes periodictable lists as 0 but Isotopes.txt
does not (U).  Each element is normalised to 100 %.
"""
import os
import sys
import periodictable as pt

here = os.path.dirname(os.path.realpath(__file__))
root = os.path.join(here, "..", "..")
REPRESENTATIVE = {   # percent, CIAAW representative isotopic compositions
    "H": {1: 99.9885, 2: 0.0115},
    "Li": {6: 7.59, 7: 92.41},
    "B": {10: 19.9, 11: 80.1},
    "C": {12: 98.93, 13: 1.07},
    "N": {14: 99.636, 15: 0.364},
    "O": {16: 99.757, 17: 0.038, 18: 0.205},
    "Mg": {24: 78.99, 25: 10.00, 26: 11.01},
    "Si": {28: 92.223, 29: 4.685, 30: 3.092},
    "S": {32: 94.99, 33: 0.75, 34: 4.25, 36: 0.01},
    "Cl": {35: 75.76, 37: 24.24},
    "Br": {79: 50.69, 81: 49.31},
}

old = {}
for line in open(os.path.join(root, "data/client/config/Isotopes.txt")):
    f = line.split()
    if len(f) >= 5:
        old[(int(f[0]), int(f[2]))] = float(f[3])

rows = {}
for (z, a), ab_old in sorted(old.items()):
    el = pt.elements[z]
    iso = el[a]
    ab = iso.abundance
    if ab == 0 and ab_old > 0:
        ab = ab_old
    rep = REPRESENTATIVE.get(el.symbol)
    if rep is not None:
        ab = rep.get(a, 0.0)
    rows.setdefault(z, []).append([el.symbol, a, iso.mass, ab])
out = ["# Z,symbol,A,mass_u,abundance_percent",
       "# Masses AME2020 (python3-periodictable 2.0.2).  Abundances: IUPAC/CIAAW",
       "# representative values for H Li B C N O Mg Si S Cl Br, else periodictable;",
       "# normalised to 100 % per element.  Rebuilt by tests/isotopes/make_data.py."]
for z in sorted(rows):
    tot = sum(r[3] for r in rows[z])
    for sym, a, m, ab in rows[z]:
        ab = 100.0 * ab / tot if tot > 0 else 0.0
        out.append("%d,%s,%d,%.9f,%.6f" % (z, sym, a, m, ab))
open(os.path.join(root, "data/client/config/IsotopeData.csv"), "w").write("\n".join(out) + "\n")
