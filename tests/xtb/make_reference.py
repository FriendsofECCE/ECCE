#!/usr/bin/env python3
"""Writes reference.json from the installed xtb: make_reference.py > reference.json"""
import json
import os
import re
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
CASES = [(f[:-4], 0) for f in sorted(os.listdir(HERE + "/molecules"))]
CASES += [("glycine", 1), ("glycine", -1)]
TERMS = ["total energy", "SCC energy", "isotropic ES", "anisotropic ES", "anisotropic XC",
         "dispersion", "repulsion energy", "HOMO-LUMO gap"]

version, out = None, {}
for name, charge in CASES:
    with tempfile.TemporaryDirectory() as d:
        uhf = str(abs(charge) % 2)
        text = subprocess.run(["xtb", HERE + "/molecules/" + name + ".xyz", "--gfn", "2", "--sp", "--verbose",
                               "--acc", "0.0001", "--chrg", str(charge), "--uhf", uhf, "--norestart"],
                              cwd=d, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True).stdout
        with open(d + "/charges") as f:
            q = [float(x) for x in f.read().split()]
    version = re.search(r"xtb version (\S+)", text).group(1)
    summary = text[text.index("SUMMARY"):]
    out["%s %+d" % (name, charge) if charge else name] = dict(
        {t: float(re.search(r":: (?:-> )?" + t + r"\s+(-?\d+\.\d+)", summary).group(1)) for t in TERMS},
        file=name + ".xyz", charge=charge, charges=q)
json.dump({"program": "xtb " + version, "options": "--gfn 2 --sp --acc 0.0001", "cases": out},
          sys.stdout, indent=1)
print()
