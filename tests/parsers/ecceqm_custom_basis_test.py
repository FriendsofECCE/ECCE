#!/usr/bin/env python3
"""ECCE-QM.expt stores an inline custom basis (#1311).

The output says only "basis custom"; the shells are in the input deck beside
it.  Without them the imported calculation has no basis record and its
orbitals fail the AO-matching check.  Uses the shipped H2+ example.
"""
import os
import shutil
import subprocess
import sys
import tempfile

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
EXAMPLE = os.path.join(REPO, "data/client/examples/genchem/"
                       "molecular-orbitals-of-diatomics/ecceqm-H2_cation")
EXPT = os.path.join(REPO, "scripts/parsers/ECCE-QM.expt")


def importGbs(withDeck):
    work = tempfile.mkdtemp(prefix="ecceqm-custom-")
    try:
        names = ["H2_cation.qmout"] + (["H2_cation.qmin"] if withDeck else [])
        for name in names:
            shutil.copy(os.path.join(EXAMPLE, name), work)
        proc = subprocess.run([sys.executable, EXPT, os.path.join(work, "H2_cation.qmout")],
                              capture_output=True, text=True)
        if proc.returncode:
            sys.exit("ECCE-QM.expt failed: " + proc.stderr)
        path = os.path.join(work, "H2_cation.gbs")
        return open(path).read() if os.path.exists(path) else None
    finally:
        shutil.rmtree(work)


gbs = importGbs(True)
if gbs is None or not gbs.startswith("NumericalBasis"):
    sys.exit("FAIL: no numerical basis written for 'basis custom': %r" % gbs)
shells = [l.split() for l in gbs.splitlines() if len(l.split()) == 2 and l.split()[0] == "H"]
if [s[1] for s in shells] != ["S", "S", "S", "P", "P", "D"]:
    sys.exit("FAIL: wrong shells %r" % shells)
if "1.407" not in gbs or "33.87" not in gbs:
    sys.exit("FAIL: exponents missing")
if importGbs(False) is not None:
    sys.exit("FAIL: a basis was invented without the input deck")
print("PASS")
