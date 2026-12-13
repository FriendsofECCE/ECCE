#!/usr/bin/env python3
"""A charged ligand prepares to the same PDBQT from an SDF and from a fragment (#1313).

The SDF states the carboxylate charge; the fragment cannot, so ecce-pdbqt derives it
from bond orders.  Both runs must write identical bytes and say which route they took.
Usage: pdbqt_formal_charge_test.py <ecce-pdbqt> <benzoate.sdf> <benzoate.frag> <work dir>
"""
import os, subprocess, sys

exe, sdf, frag, work = [os.path.abspath(a) for a in sys.argv[1:5]]
os.makedirs(work, exist_ok=True)
a, b = os.path.join(work, "from_sdf.pdbqt"), os.path.join(work, "from_frag.pdbqt")
r1 = subprocess.run([exe, "--ligand", sdf, "--name", "benzoate", "-o", a],
                    capture_output=True, text=True)
r2 = subprocess.run([exe, "--frag", frag, "--atoms", "1-14", "--as", "ligand",
                     "--name", "benzoate", "-o", b], capture_output=True, text=True)
fail = []
for r in (r1, r2):
    if r.returncode != 0:
        fail.append("exit %d: %s" % (r.returncode, r.stderr.strip()))
if not fail:
    ta, tb = open(a).read(), open(b).read()
    if ta != tb:
        fail.append("PDBQT differs between the SDF and fragment routes:\n"
                    + "".join(l for l in __import__("difflib").unified_diff(
                        ta.splitlines(True), tb.splitlines(True), "sdf", "frag")))
    if "from the input file" not in r1.stdout:
        fail.append("SDF route line missing: %r" % r1.stdout)
    if "derived from bond orders" not in r2.stdout:
        fail.append("fragment route line missing: %r" % r2.stdout)
    for r in (r1, r2):
        if len([l for l in r.stdout.splitlines() if "formal charges" in l]) != 1:
            fail.append("expected exactly one route line: %r" % r.stdout)
print("FAIL" if fail else "ok", "\n".join(fail))
sys.exit(1 if fail else 0)
