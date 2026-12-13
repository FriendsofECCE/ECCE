#!/usr/bin/env python3
"""--keep-residue adds residues to the receptor; it never replaces the protein (#1363).

Real 1iep: protein plus STI (inhibitor), CL and HOH.  Hydrogens are left
alone (--no-add-hydrogens) so the counts are pure selection.
Usage: pdbqt_keep_residue_test.py <ecce-pdbqt> <1iep.pdb> <work dir>
"""
import os, subprocess, sys

EXE, PDB, WORK = (os.path.abspath(a) for a in sys.argv[1:4])
os.makedirs(WORK, exist_ok=True)

def count(tag, keep):
    out = os.path.join(WORK, tag + ".pdbqt")
    cmd = [EXE, "--receptor", PDB, "--no-add-hydrogens", "-o", out]
    if keep:
        cmd += ["--keep-residue", keep]
    p = subprocess.run(cmd, capture_output=True, text=True)
    if p.returncode != 0:
        return None, p.stderr.strip()
    n = sum(1 for l in open(out) if l.startswith(("ATOM", "HETATM")))
    return n, ""

base, err = count("plain", "")
fail = []
if base is None or base < 1000:
    print("FAIL plain receptor: %s %s" % (base, err)); sys.exit(1)
print("ok   plain receptor: %d atoms" % base)
for keep in ("STI", "CL", "HOH", "STI,CL,HOH"):
    n, err = count("keep_" + keep.replace(",", "_"), keep)
    ok = n is not None and n > base
    print(("ok   " if ok else "FAIL ") + "--keep-residue %s: %s atoms (plain %d) %s"
          % (keep, n, base, err))
    if not ok:
        fail.append(keep)
sys.exit(1 if fail else 0)
