#!/usr/bin/env python3
"""run_tests.py ECCE-XTB: every energy term against the stored numbers of xtb."""
import json
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ENERGY, GAP, CHARGE = 1e-6, 1e-4, 1e-5  # hartree, eV, e

with open(HERE + "/reference.json") as f:
    cases = json.load(f)["cases"]
bad = 0
for name, ref in cases.items():
    p = subprocess.run([sys.argv[1], HERE + "/molecules/" + ref["file"], "--chrg", str(ref["charge"])],
                       stdout=subprocess.PIPE, text=True)
    head, _, tail = p.stdout.partition("atomic charges")
    got = {m.group(1): float(m.group(2)) for m in re.finditer(r"^(\S.*?)\s{2,}(-?\d+\.\d+)", head, re.M)}
    diff = {t: got.get(t, float("nan")) - v for t, v in ref.items() if isinstance(v, float)}
    q = [float(l.split()[1]) for l in tail.split("\n") if len(l.split()) == 2]
    dq = max([abs(a - b) for a, b in zip(q, ref["charges"])] or [9.0])
    ok = (p.returncode == 0 and len(q) == len(ref["charges"]) and dq < CHARGE and
          all(abs(d) < (GAP if t.endswith("gap") else ENERGY) for t, d in diff.items()))
    bad += not ok
    print("%-4s %-20s" % ("ok" if ok else "FAIL", name),
          " ".join("%s %.0e" % (t.replace("anisotropic", "an.").replace(" energy", ""), d) for t, d in diff.items()), "q %.0e" % dq)
print("%d of %d cases differ" % (bad, len(cases)))
sys.exit(bad != 0)
