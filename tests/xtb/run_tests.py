#!/usr/bin/env python3
"""run_tests.py ECCE-XTB: every energy term against the stored numbers of xtb."""
import json
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ENERGY, GAP, CHARGE, FORCE = 1e-8, 1e-4, 1e-5, 1e-6  # hartree, eV, e, hartree/bohr

with open(HERE + "/reference.json") as f:
    cases = json.load(f)["cases"]
LANTHANIDES = "La Ce Pr Nd Pm Sm Eu Gd Tb Dy Ho Er Tm Yb Lu".split()


def core_unpaired(path):
    """xtb's --uhf counts the valence electrons and ecce-se's all of them, so
    the 4f^n core of La-Lu adds its unpaired electrons (Hund's rule)."""
    with open(path) as f:
        rows = [l.split() for l in f.read().split("\n")[2:]]
    n = [LANTHANIDES.index(r[0]) for r in rows if r and r[0] in LANTHANIDES]
    return sum(k if k <= 7 else 14 - k for k in n)


bad = 0
for name, ref in cases.items():
    uhf = ref["uhf"] + core_unpaired(HERE + "/molecules/" + ref["file"])
    p = subprocess.run([sys.argv[1], HERE + "/molecules/" + ref["file"], "--chrg", str(ref["charge"]),
                        "--uhf", str(uhf), "--grad"],
                       stdout=subprocess.PIPE, text=True)
    head, _, tail = p.stdout.partition("atomic charges")
    got = {m.group(1): float(m.group(2)) for m in re.finditer(r"^(\S.*?)\s{2,}(-?\d+\.\d+)", head, re.M)}
    diff = {t: got.get(t, float("nan")) - v for t, v in ref.items() if isinstance(v, float)}
    tail, _, force = tail.partition("gradient (Eh/bohr)")
    q = [float(l.split()[1]) for l in tail.split("\n") if len(l.split()) == 2]
    dq = max([abs(a - b) for a, b in zip(q, ref["charges"])] or [9.0])
    g = [[float(x) for x in l.split()[1:]] for l in force.split("\n") if len(l.split()) == 4]
    dg = max([abs(a - b) for u, v in zip(g, ref["gradient"]) for a, b in zip(u, v)] or [9.0])
    # Nothing pulls or turns the whole molecule.
    with open(HERE + "/molecules/" + ref["file"]) as f:
        r = [[float(x) / 0.52917721092 for x in l.split()[1:4]] for l in f.read().split("\n")[2:] if l]
    net = max([abs(sum(a[k] for a in g)) for k in range(3)] +
              [abs(sum(a[i] * b[j] - a[j] * b[i] for a, b in zip(r, g))) for i, j in ((0, 1), (0, 2), (1, 2))])
    ok = (len(g) == len(r) and dg < FORCE and net < 1e-9 and p.returncode == 0 and len(q) == len(ref["charges"]) and dq < CHARGE and
          all(abs(d) < (GAP if t.endswith("gap") else ENERGY) for t, d in diff.items()))
    bad += not ok
    print("%-4s %-20s" % ("ok" if ok else "FAIL", name),
          " ".join("%s %.0e" % (t.replace("anisotropic", "an.").replace(" energy", ""), d) for t, d in diff.items()), "q %.0e grad %.0e net %.0e" % (dq, dg, net))
print("%d of %d cases differ" % (bad, len(cases)))
sys.exit(bad != 0)
