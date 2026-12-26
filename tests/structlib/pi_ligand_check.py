#!/usr/bin/env python3
"""Geometry of the larger pi ligands of the Structure Library (no build needed).

    tests/structlib/pi_ligand_check.py [library-dir]

Per ligand: formula, no nubs, the pi carbons first in the file, bond lengths in
the textbook range (compared at two decimals, as such ranges are quoted), flat
pi rings, and one flat face for the two C=C of COD and NBD, which a metal needs.
Exit 1 on failure.
"""
import math
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
LIB = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "data", "client", "StructureLibrary")

AROMATIC, DOUBLE, TRIPLE = (1.39, 1.42), (1.33, 1.40), (1.20, 1.21)
# name -> (formula, charge word, size of the pi ring that stands first in the file, or 0)
LIGANDS = {
    "Pentamethylcyclopentadienyl": ("C10H15", "anion", 5), "Indenyl": ("C9H7", "anion", 0),
    "Hexamethylbenzene": ("C12H18", "neutral", 6), "p_Cymene": ("C10H14", "neutral", 6),
    "Tropylium": ("C7H7", "cation", 7), "Cyclooctatetraenide": ("C8H8", "dianion", 8),
    "Cyclooctadiene": ("C8H12", "neutral", 0), "Norbornadiene": ("C7H8", "neutral", 0),
    "Dibenzylideneacetone": ("C17H14O", "neutral", 0), "Acetylene": ("C2H2", "neutral", 0),
    "Diphenylacetylene": ("C14H10", "neutral", 0), "2_Butyne": ("C4H6", "neutral", 0)}

failures = 0


def check(ok, what):
    global failures
    if not ok:
        failures += 1
        print("FAIL  " + what)


def read(name):
    text = open(os.path.join(LIB, "Inorganic", "Ligands", name + ".mvm")).read()
    rows = [l.split() for l in text.split("atom_list:\n")[1].split("num_bonds:")[0].splitlines()]
    bonds = [l.split() for l in text.split("bond_list:\n")[1].splitlines() if l.strip()]
    return (text, [r[0] for r in rows], [tuple(map(float, r[1:4])) for r in rows],
            {(int(a) - 1, int(b) - 1): float(o) for a, b, o in bonds})


def offPlane(points):
    """Largest distance (A) of a point from the plane through the first three."""
    a, b, c = points[:3]
    u, v = [b[i] - a[i] for i in range(3)], [c[i] - a[i] for i in range(3)]
    n = [u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]]
    size = math.hypot(*n)
    return max(abs(sum(n[i] * (p[i] - a[i]) for i in range(3))) / size for p in points)


def formula(symbols):
    return "".join(e + (str(symbols.count(e)) if symbols.count(e) > 1 else "")
                   for e in ("C", "H", "O") if e in symbols)


def rings(bonds, n, size):
    """Rings of `size` atoms, as sorted tuples."""
    near = {i: {b if a == i else a for a, b in bonds if i in (a, b)} for i in range(n)}
    found = set()

    def walk(path):
        if len(path) == size:
            if path[0] in near[path[-1]]:
                found.add(tuple(sorted(path)))
            return
        for x in near[path[-1]]:
            if x not in path:
                walk(path + [x])
    for i in range(n):
        walk([i])
    return found


for name, (want, charge, first) in LIGANDS.items():
    text, sym, pos, bonds = read(name)
    n = len(sym)
    check(formula(sym) == want, "%s is %s, expected %s" % (name, formula(sym), want))
    check(re.search(r"\b%s\b" % charge, text.split("title:")[0]), "%s: its comment does not say %s" % (name, charge))
    check("Nub" not in sym, name + " has a nub")
    check(sym == sorted(sym, key=lambda s: s == "H"), name + ": hydrogens do not stand last")
    flat = set()
    for size in (5, 6, 7, 8):
        for ring in rings(bonds, n, size):
            degree = [sum(i in b for b in bonds) for i in ring]
            if max(degree) == 3 and all(sym[i] == "C" for i in ring):
                flat.add(ring)
    for ring in flat:
        check(offPlane([pos[i] for i in ring]) < 0.02, "%s: ring %s is not flat" % (name, ring))
    if first:
        check(tuple(range(first)) in flat, "%s: atoms 1-%d are not its flat ring" % (name, first))
    for (a, b), order in bonds.items():
        d = round(math.dist(pos[a], pos[b]), 2)
        if "H" in (sym[a], sym[b]):
            # An sp carbon holds its hydrogen closer: 1.06 A in acetylene.
            low, high = (1.06, 1.06) if name == "Acetylene" else (1.08, 1.10)
        elif "O" in (sym[a], sym[b]):
            low, high = 1.20, 1.24
        elif any(a in r and b in r for r in flat):
            # The six-ring of indenyl is half a diene: short outside, long at the fusion.
            # A phenyl substituent, which binds no metal here, has 1.38 A beside its ipso bonds.
            low, high = ((1.38, 1.46) if name == "Indenyl" else (1.38, 1.42)
                         if name in ("Dibenzylideneacetone", "Diphenylacetylene") else AROMATIC)
        elif order == 3:
            low, high = TRIPLE
        elif order == 2:
            low, high = DOUBLE
        else:
            low, high = 1.41, 1.57
        check(low <= d <= high, "%s: %s%d-%s%d is %.2f A, expected %.2f to %.2f"
              % (name, sym[a], a + 1, sym[b], b + 1, d, low, high))
    if name in ("Cyclooctadiene", "Norbornadiene"):
        double = [b for b, order in bonds.items() if order == 2]
        four = [i for b in double for i in b]
        check(len(double) == 2 and offPlane([pos[i] for i in four]) < 0.02,
              name + ": its two C=C do not share one plane")
        mid = [[(pos[a][k] + pos[b][k]) / 2 for k in range(3)] for a, b in double]
        check(2.3 < math.dist(*mid) < 3.0, name + ": its two C=C are too far apart for one metal")
        for a, b in double:
            # Z: the chain leaves both ends of the C=C on the same side.
            va, vb = [next([pos[x][k] - pos[i][k] for k in range(3)] for x in range(n)
                           if sym[x] == "C" and x != j and ((i, x) in bonds or (x, i) in bonds))
                      for i, j in ((a, b), (b, a))]
            check(sum(p * q for p, q in zip(va, vb)) > 0, name + ": a C=C is not Z")
    if name == "Dibenzylideneacetone":
        heavy = [pos[i] for i in range(n) if sym[i] != "H"]
        check(offPlane(heavy) < 0.1, name + " is not flat")
print("%d ligands, %d failures" % (len(LIGANDS), failures))
sys.exit(1 if failures else 0)
