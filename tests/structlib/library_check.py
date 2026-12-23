#!/usr/bin/env python3
"""Sanity check of every Structure Library entry (no build needed).

    tests/structlib/library_check.py [library-dir]

Per .mvm: readable, atoms not closer than 0.6 A, bonded pairs within a factor
of the covalent-radius sum, no isolated atom unless the file has no bonds at
all, H/C/N/O/halogen valence, and a formula in the file name matches the atoms.
Library polymers (Fibres) and polyoxometalates are exempt from the valence
rule (metal-oxo bonding); Nub pseudo-atoms are skipped.  Exit 1 on failure.
"""
import math
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
LIB = sys.argv[1] if len(sys.argv) > 1 else os.path.join(
    ROOT, "data", "client", "StructureLibrary")

# Covalent radii (Cordero 2008), A
RAD = {"H": .31, "He": .28, "B": .84, "C": .76, "N": .71, "O": .66, "F": .57,
       "Na": 1.66, "Al": 1.21, "Si": 1.11, "P": 1.07, "S": 1.05, "Cl": 1.02,
       "Ti": 1.60, "V": 1.53, "Cr": 1.39, "Fe": 1.32, "Zn": 1.22, "Ga": 1.22,
       "Se": 1.20, "Br": 1.20, "Nb": 1.64, "Mo": 1.54, "Sn": 1.39, "Te": 1.38,
       "I": 1.39, "Ta": 1.70, "W": 1.62}
# maximum valence (sum of bond orders) of the main-group atoms
MAXVAL = {"H": 1, "C": 4, "N": 4, "O": 3, "F": 1, "Cl": 1, "Br": 1, "I": 1}
EXEMPT_VALENCE = ("Polyoxometalates", "Fibres", "Ligands", "Diatomics")
# entries meant to hold an unbonded atom (ion in a crown ether)
UNBONDED_OK = ("Na-18-crown-6",)


def read(path):
    lines = open(path, errors="replace").read().splitlines()
    txt = "\n".join(lines)
    n = int(re.search(r"^num_atoms:\s*(\d+)", txt, re.M).group(1))
    nb = re.search(r"^num_bonds:\s*(\d+)", txt, re.M)
    nb = int(nb.group(1)) if nb else 0
    i = [l.strip() for l in lines].index("atom_list:") + 1
    atoms = []
    for l in lines[i:i + n]:
        f = l.split()
        e = re.sub(r"[^A-Za-z].*", "", f[0])
        atoms.append((e[:1].upper() + e[1:].lower(), tuple(map(float, f[1:4]))))
    bonds = []
    if nb:
        j = [l.strip() for l in lines].index("bond_list:") + 1
        for l in lines[j:j + nb]:
            f = l.split()
            bonds.append((int(f[0]) - 1, int(f[1]) - 1, float(f[2]) if len(f) > 2 else 1.0))
    return atoms, bonds


def formula_of(atoms):
    c = {}
    for s, _ in atoms:
        if s != "Nub":
            c[s] = c.get(s, 0) + 1
    return c


def name_formula(name):
    """Element counts if the whole name is a formula like C2H6O or H2O, else None."""
    if not re.fullmatch(r"(?:[A-Z][a-z]?\d*)+", name) or not re.search(r"\d", name):
        return None
    c = {}
    for s, k in re.findall(r"([A-Z][a-z]?)(\d*)", name):
        c[s] = c.get(s, 0) + int(k or 1)
    return c


def check(path):
    rel = os.path.relpath(path, LIB)
    err = []
    try:
        atoms, bonds = read(path)
    except Exception as e:
        return ["unreadable: %s" % e]
    if not atoms:
        return ["no atoms"]
    pos = [p for _, p in atoms]
    sym = [s for s, _ in atoms]
    for s in set(sym) - set(RAD) - {"Nub"}:
        err.append("unknown element %s" % s)
    d = lambda a, b: math.dist(pos[a], pos[b])
    for a in range(len(atoms)):
        for b in range(a + 1, len(atoms)):
            if "Nub" not in (sym[a], sym[b]) and d(a, b) < 0.6:
                err.append("atoms %d %d only %.2f A apart" % (a + 1, b + 1, d(a, b)))
    val = [0.0] * len(atoms)
    deg = [0] * len(atoms)
    for a, b, o in bonds:
        if not (0 <= a < len(atoms) and 0 <= b < len(atoms)) or a == b:
            err.append("bad bond %d %d" % (a + 1, b + 1))
            continue
        deg[a] += 1; deg[b] += 1
        if o < 1 and (sym[a] in MAXVAL) != (sym[b] in MAXVAL):
            continue  # Metal-order bond of a pi ligand
        val[a] += o; val[b] += o
        if "Nub" in (sym[a], sym[b]) or not {sym[a], sym[b]} <= set(RAD):
            continue
        if any(x in rel for x in ("Polyoxometalates",)):
            continue  # metal-oxo lengths: structlib_pom
        r = d(a, b) / (RAD[sym[a]] + RAD[sym[b]])
        if not 0.75 <= r <= 1.3:
            err.append("bond %s%d-%s%d %.2f A is %.2f x the radius sum"
                       % (sym[a], a + 1, sym[b], b + 1, d(a, b), r))
        if o not in (0.5, 1, 1.5, 2, 3, 4) and not 0 < o <= 4:
            err.append("bond order %g" % o)
    if bonds:
        for a in range(len(atoms)):
            if deg[a] == 0 and sym[a] != "Nub" and not any(u in rel for u in UNBONDED_OK):
                err.append("atom %s%d has no bond" % (sym[a], a + 1))
    if not any(x in rel for x in EXEMPT_VALENCE):
        for a, s in enumerate(sym):
            if s in MAXVAL and val[a] > MAXVAL[s] + 1e-6:
                err.append("%s%d valence %g > %d" % (s, a + 1, val[a], MAXVAL[s]))
    nf = name_formula(os.path.splitext(os.path.basename(path))[0])
    if nf and set(nf) <= set(RAD) and nf != formula_of(atoms):
        err.append("name says %s, file has %s" % (nf, formula_of(atoms)))
    return err


bad = 0
n = 0
for dp, _, fs in sorted(os.walk(LIB)):
    for f in sorted(fs):
        if not f.endswith(".mvm"):
            continue
        n += 1
        errs = check(os.path.join(dp, f))
        for e in errs:
            print("FAIL %s: %s" % (os.path.relpath(os.path.join(dp, f), LIB), e))
        bad += bool(errs)
print("%d files, %d with problems" % (n, bad))
sys.exit(1 if bad else 0)
