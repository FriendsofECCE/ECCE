#!/usr/bin/env python3
"""The stored ECCE-PW / Quantum ESPRESSO comparison (#1190): docs/pw/validation.md
is the table made from tests/pw/validation_reference.json, and the differences
stay inside the limits the page states.  Needs neither program: both sets of
numbers are in the file.

    tests/pw/validation_reference_test.py
    tests/pw/validation_reference_test.py --run ECCE_PW PSEUDODOJO_PBE

With --run this ecce-pw calculates the five crystals of the ticket again from the
stored inputs, and the cell of two; the results are held against the stored
numbers of Quantum ESPRESSO, so pw.x is not needed.
"""
import argparse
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


crystals = json.loads(REF.read_text())["crystals"]


def compare(n, e, q):
    level = "fermi" if "fermi" in e else "gap"
    d = (abs(e["energy"] - q["energy"]) * EV * 1000, abs(e[level] - q[level]) * 1000, abs(e["pressure"] - q["pressure"]))
    for what, x in zip(("energy", "level", "pressure"), d):
        check(x <= LIMITS[what], "%s %s differs by %.3f (limit %g)" % (n, what, x, LIMITS[what]))


def compareCell(n, e, q):
    x = abs(e["a"] / q["a"] - 1) * 100
    check(x <= LIMITS["lattice"], "%s relaxed a differs by %.4f %% (limit %g)" % (n, x, LIMITS["lattice"]))


def calculate(program, pseudo):
    sys.path.insert(0, str(HERE))
    import make_validation as mv
    for n in ("Si", "diamond", "graphite", "NaCl", "Al"):
        for key in ("ecce", "ecce_relax") if n in ("Si", "Al") else ("ecce",):
            with tempfile.TemporaryDirectory() as tmp:
                text = crystals[n][key]["input"].replace("PSEUDODOJO", str(Path(pseudo).resolve()))
                (Path(tmp) / "in").write_text(text)
                with open(Path(tmp) / "out", "w") as out:
                    code = subprocess.run([str(Path(program).resolve()), "--threads", "2", "in"], cwd=tmp, stdout=out).returncode
                check(code == 0, "%s: ecce-pw ended normally" % n)
                if code:
                    continue
                r = mv.read_ecce(mv.CRYSTALS[n], Path(tmp), key == "ecce_relax")
            (compareCell if key == "ecce_relax" else compare)(n, r, crystals[n][key.replace("ecce", "qe")])


parser = argparse.ArgumentParser()
parser.add_argument("--run", nargs=2, metavar=("ECCE_PW", "PSEUDODOJO_PBE"))
args = parser.parse_args()
if args.run:
    calculate(*args.run)
    sys.exit(1 if failed else 0)

with tempfile.TemporaryDirectory() as tmp:
    copy = Path(tmp) / "validation.md"
    shutil.copy(DOC, copy)
    subprocess.run([sys.executable, str(HERE / "make_validation.py"), "table", str(REF), str(copy)], check=True)
    check(copy.read_text() == DOC.read_text(), "docs/pw/validation.md is the table of validation_reference.json")

both = {n: r for n, r in crystals.items() if {"qe", "ecce"} <= r.keys()}
check(len(both) == 12, "twelve crystals have both programs (%d)" % len(both))
for n, r in both.items():
    compare(n, r["ecce"], r["qe"])
for n, r in crystals.items():
    if {"qe_relax", "ecce_relax"} <= r.keys():
        compareCell(n, r["ecce_relax"], r["qe_relax"])
sys.exit(1 if failed else 0)
