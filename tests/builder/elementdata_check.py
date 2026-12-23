#!/usr/bin/env python3
"""Compares data/client/config/ElementData with sources installed on the
machine (python3-periodictable, python3-ase, python3-openbabel) and lists
every difference above 1 %. Exit 0 always: it is a report, not a gate.

Run from the repository root:  python3 -I tests/builder/elementdata_check.py
"""
import sys

try:
    import periodictable as pt
    from ase.data import atomic_masses_iupac2016 as ase_mass
    from openbabel import openbabel as ob
except ImportError as e:
    print("skipped: " + str(e))
    sys.exit(0)

path = sys.argv[1] if len(sys.argv) > 1 else "data/client/config/ElementData"
rows = [l.rstrip("\n").split("|") for l in open(path) if l[0] != "#"]
checked = diff = 0
def cmp(sym, kind, ours, theirs, source):
    global checked, diff
    if ours == "-" or not theirs:
        return
    checked += 1
    o = float(ours.strip("[]"))
    if abs(o - theirs) > 0.01 * abs(theirs):
        diff += 1
        print("%-3s %-12s ECCE %-8g %-18s %-8g (%+.1f %%)" % (
            sym, kind, o, source, theirs, 100 * (o - theirs) / theirs))
for f in rows:
    z, sym = int(f[0]), f[1]
    if "[" not in f[3]:
        cmp(sym, "mass", f[3], pt.elements[z].mass, "periodictable")
        cmp(sym, "mass", f[3], float(ase_mass[z]), "ase")
    cmp(sym, "covalent", f[11], pt.elements[z].covalent_radius, "periodictable")
    cmp(sym, "covalent", f[11], ob.GetCovalentRad(z), "openbabel")
    cmp(sym, "vdW", f[12], ob.GetVdwRad(z), "openbabel")
    cmp(sym, "Pauling EN", f[8], ob.GetElectroNeg(z), "openbabel")
    cmp(sym, "IE1 (eV)", f[9], ob.GetIonization(z), "openbabel")
    cmp(sym, "EA (eV)", f[10], ob.GetElectronAffinity(z), "openbabel")
print("%d comparisons, %d differ by more than 1 %%" % (checked, diff))
