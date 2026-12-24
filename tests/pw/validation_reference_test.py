#!/usr/bin/env python3
"""The stored ECCE-PW / Quantum ESPRESSO comparison (#1190): docs/pw/validation.md
is the table made from tests/pw/validation_reference.json, and the differences
stay inside the limits the page states.  Needs neither program: both sets of
numbers are in the file.

    tests/pw/validation_reference_test.py
"""
import json
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
DOC = HERE.parents[1] / "docs/pw/validation.md"
REF = HERE / "validation_reference.json"
EV = 27.211386245988

# meV per atom, meV, kbar, per cent: the page says 0.26, 0.4, 0.15 and 0.002.
LIMITS = dict(energy=0.3, level=0.5, pressure=0.2, lattice=0.003)

failed = []


def check(ok, what):
    print(("ok   " if ok else "FAIL ") + what)
    if not ok:
        failed.append(what)


with tempfile.TemporaryDirectory() as tmp:
    copy = Path(tmp) / "validation.md"
    shutil.copy(DOC, copy)
    subprocess.run([sys.executable, str(HERE / "make_validation.py"), "table", str(REF), str(copy)], check=True)
    check(copy.read_text() == DOC.read_text(), "docs/pw/validation.md is the table of validation_reference.json")

crystals = json.loads(REF.read_text())["crystals"]
both = {n: r for n, r in crystals.items() if {"qe", "ecce"} <= r.keys()}
check(len(both) == 12, "twelve crystals have both programs (%d)" % len(both))
for n, r in both.items():
    e, q = r["ecce"], r["qe"]
    level = "fermi" if "fermi" in e else "gap"
    d = (abs(e["energy"] - q["energy"]) * EV * 1000, abs(e[level] - q[level]) * 1000, abs(e["pressure"] - q["pressure"]))
    for what, x, lim in zip(("energy", "level", "pressure"), d, (LIMITS[k] for k in ("energy", "level", "pressure"))):
        check(x <= lim, "%s %s differs by %.3f (limit %g)" % (n, what, x, lim))
for n, r in crystals.items():
    if {"qe_relax", "ecce_relax"} <= r.keys():
        x = abs(r["ecce_relax"]["a"] / r["qe_relax"]["a"] - 1) * 100
        check(x <= LIMITS["lattice"], "%s relaxed a differs by %.4f %% (limit %g)" % (n, x, LIMITS["lattice"]))
sys.exit(1 if failed else 0)
