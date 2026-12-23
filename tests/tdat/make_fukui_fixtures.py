#!/usr/bin/env python3
"""Formaldehyde and its two ions for the Fukui functions (#802), from real
ECCE-QM runs (B3LYP/6-31G*, one geometry).  Run from the repo root with
ECCE_QM and ECCE_BASIS_DIR=data/admin/basissets; needs seconds.

  tests/tdat/fukui-fixtures/{h2co,h2co_electron_added,h2co_electron_removed}
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(ROOT, "tests", "builder"))
import make_densitymap_fixtures as conv   # noqa: E402

CASES = {"h2co": ("0", "1", "b3lyp"),
         "h2co_electron_added": ("-1", "2", "ub3lyp"),
         "h2co_electron_removed": ("1", "2", "ub3lyp")}
#  What the test reads; the rest of a run's properties stays out.
KEEP = {"MO", "MOBETA", "MOAOORDER", "ORBENG", "ORBENGBETA", "ORBOCC", "ORBOCCBETA",
        "MULLIKEN", ".ecce-meta"}

for name, (charge, mult, method) in CASES.items():
    work = tempfile.mkdtemp(prefix="fukui-fixture-")
    try:
        subprocess.check_call(
            [sys.executable, os.path.join(ROOT, "tests", "modiagram", "makecalc.py"),
             "ecceqm", "h2co", "0", os.path.join(work, "raw"), "--no-rotate",
             "--method", method, "--multiplicity", mult, "--charge", charge,
             "--spherical-flag", "--props", "MULLIKEN"])
        conv.SRC = work
        out = os.path.join(HERE, "fukui-fixtures", name)
        conv.convert(name, "raw", out)
        for f in os.listdir(os.path.join(out, "Props")):
            if f not in KEEP:
                os.remove(os.path.join(out, "Props", f))
    finally:
        shutil.rmtree(work, ignore_errors=True)
print("ok")
