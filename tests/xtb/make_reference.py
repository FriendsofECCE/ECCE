#!/usr/bin/env python3
"""Writes reference.json from the installed xtb: make_reference.py > reference.json"""
import json
import os
import re
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
IONS = {"sodium-water3": (1, 0), "magnesium-water6": (2, 0), "zinc-ammine4": (2, 0), "iron-water6": (2, 4)}
CASES = [(f[:-4], *IONS.get(f[:-4], (0, 0))) for f in sorted(os.listdir(HERE + "/molecules"))]
CASES += [("glycine", 1, 1), ("glycine", -1, 1)]
# Two unpaired electrons; the last one has singly occupied levels of one energy.
CASES += [("water", 0, 2), ("formaldehyde", 0, 2), ("glycine", 0, 2), ("benzene", 0, 2)]
TERMS = ["total energy", "SCC energy", "isotropic ES", "anisotropic ES", "anisotropic XC",
         "dispersion", "repulsion energy", "HOMO-LUMO gap"]

version, out = None, {}
for name, charge, uhf in CASES:
    with tempfile.TemporaryDirectory() as d:
        text = subprocess.run(["xtb", HERE + "/molecules/" + name + ".xyz", "--gfn", "2", "--grad", "--verbose",
                               "--acc", "0.0001", "--chrg", str(charge), "--uhf", str(uhf), "--norestart"],
                              cwd=d, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True).stdout
        with open(d + "/charges") as f:
            q = [float(x) for x in f.read().split()]
        with open(d + "/gradient") as f:  # Turbomole's form: positions, then forces
            g = [[float(x.replace("D", "E")) for x in l.split()] for l in f if len(l.split()) == 3]
    version = re.search(r"xtb version (\S+)", text).group(1)
    summary = text[text.index("SUMMARY"):]
    label = name + (" %+d" % charge if charge and name not in IONS else "") + (" triplet" if uhf == 2 else "")
    out[label] = dict(
        {t: float(re.search(r":: (?:-> )?" + t + r"\s+(-?\d+\.\d+)", summary).group(1)) for t in TERMS},
        file=name + ".xyz", charge=charge, uhf=uhf, charges=q, gradient=g)
json.dump({"program": "xtb " + version, "options": "--gfn 2 --grad --acc 0.0001", "cases": out},
          sys.stdout, indent=1)
print()
