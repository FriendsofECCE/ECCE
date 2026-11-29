#!/usr/bin/env python3
"""A ligand with some hydrogens but not the polar ones still gets its donors (#1360).

Two ethanol SDF files that differ only in the two carbon hydrogens; neither has
the hydroxyl hydrogen.  ecce-pdbqt must type an HD in both.
Usage: pdbqt_partial_h_test.py <ecce-pdbqt> <work dir>
"""
import os, subprocess, sys

EXE = os.path.abspath(sys.argv[1])
WORK = os.path.abspath(sys.argv[2])
os.makedirs(WORK, exist_ok=True)

HEAVY = [("C", 0.000, 0.000, 0.000), ("C", 1.520, 0.000, 0.000),
         ("O", 2.000, 1.350, 0.000)]
CH = [("H", 1.900, -0.500, 0.880), ("H", 1.900, -0.500, -0.880)]

def sdf(name, atoms):
    bonds = [(1, 2), (2, 3)] + [(2, 4 + k) for k in range(len(atoms) - 3)]
    out = [name, "  hand-made", "", "%3d%3d  0  0  0  0  0  0  0  0999 V2000"
           % (len(atoms), len(bonds))]
    for sym, x, y, z in atoms:
        out.append("%10.4f%10.4f%10.4f %-3s 0  0  0  0  0  0  0  0  0  0  0  0"
                   % (x, y, z, sym))
    for a, b in bonds:
        out.append("%3d%3d  1  0" % (a, b))
    out += ["M  END", "$$$$", ""]
    path = os.path.join(WORK, name + ".sdf")
    open(path, "w").write("\n".join(out))
    return path

fail = []
for name, atoms in (("ethanol_noH", HEAVY), ("ethanol_CH", HEAVY + CH)):
    src = sdf(name, atoms)
    qt = os.path.join(WORK, name + ".pdbqt")
    p = subprocess.run([EXE, "--ligand", src, "-o", qt], capture_output=True, text=True)
    types = []
    if p.returncode == 0:
        for line in open(qt):
            if line.startswith(("ATOM", "HETATM")):
                types.append(line.split()[-1])
    ok = p.returncode == 0 and "HD" in types
    print(("ok   " if ok else "FAIL ") + "%s: atom types %s%s"
          % (name, types, "" if p.returncode == 0 else " " + p.stderr.strip()))
    if not ok:
        fail.append(name)
sys.exit(1 if fail else 0)
