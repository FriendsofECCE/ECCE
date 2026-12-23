#!/usr/bin/env python3
"""NWChem.expt stores the basis for every way the input declares it (#567).

A bare "basis" or "basis spherical" block is the default "ao basis"; the
importer only recognised the quoted form and so stored no basis.  The deck
echo of a real water output is rewritten into each form.
"""
import os
import subprocess
import sys
import tempfile

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
FIXTURE = os.path.join(REPO, "tests/parsers/fixtures/nwchem/h2o_freq_thermo.nwout")
EXPT = os.path.join(os.environ.get("ECCE_TEST_PARSERS_DIR") or os.path.join(REPO, "scripts/parsers"), "NWChem.expt")
ORIG = "basis\n  * library STO-3G\nend\n"

CASES = [
    ("bare wildcard", "basis\n  * library 6-31G*\nend\n", "6-31g*", "cartesian"),
    ("spherical wildcard", "basis spherical\n  * library 6-31G*\nend\n", "6-31g*", "spherical"),
    ("quoted spherical", 'basis "ao basis" spherical\n  * library 6-31G*\nend\n', "6-31g*", "spherical"),
    ("cartesian print", "basis cartesian print\n  * library cc-pVDZ\nend\n", "cc-pvdz", "cartesian"),
    ("per element", "basis spherical\n  O library 6-31G*\n  H library 6-31G*\nend\n", "6-31g*", "spherical"),
]


def importGbs(deck):
    text = open(FIXTURE).read()
    assert ORIG in text
    with tempfile.TemporaryDirectory(prefix="nwbasis-") as work:
        out = os.path.join(work, "x.nwout")
        with open(out, "w") as f:
            f.write(text.replace(ORIG, deck))
        proc = subprocess.run([sys.executable, EXPT, out], capture_output=True, text=True)
        if proc.returncode:
            sys.exit("NWChem.expt failed: " + proc.stderr)
        path = os.path.join(work, "x.gbs")
        return (open(path).read() if os.path.exists(path) else "") or None


for label, deck, name, mode in CASES:
    gbs = importGbs(deck)
    if gbs is None:
        sys.exit("FAIL %s: no basis stored" % label)
    for want in ('basis "ao basis" ' + mode, 'O library "%s"' % name, 'H library "%s"' % name):
        if want not in gbs:
            sys.exit("FAIL %s: %r missing from\n%s" % (label, want, gbs))

# A named basis other than "ao basis" is not read and must not become the AO basis.
if importGbs('basis "cd basis"\n  * library "DGauss A1 DFT Coulomb Fitting"\nend\n') is not None:
    sys.exit('FAIL: a "cd basis" block was stored as the AO basis')
print("PASS")
