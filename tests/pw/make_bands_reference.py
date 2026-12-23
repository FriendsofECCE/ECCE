#!/usr/bin/env python3
"""Makes bands_reference.json: bands of Si along L-Gamma-X from pw.x, an SCF and
then calculation='bands' at its density, as ecce-pw does for a kpath block.

usage: make_bands_reference.py PSEUDODOJO_DIR WORK_DIR OUT.json
"""
import json
import subprocess
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

from make_scf_reference import CASES, numbers, qe_input, run
from run_tests import L_G_X

BANDS = 8


def main():
    pseudo, work, target = (Path(a).resolve() for a in sys.argv[1:4])
    c = dict(CASES["si_pbe"], bands=5)
    result = run("si_bands", c, pseudo, work)            # leaves the density in x.save
    d = work / "si_bands"
    points = []
    for a, b in zip(L_G_X, L_G_X[1:]):
        points += [[x + (y - x) * i / a[4] for x, y in zip(a[:3], b[:3])] for i in range(a[4])]
    points.append(L_G_X[-1][:3])
    text = qe_input(dict(c, bands=BANDS), pseudo / "pbe").split("K_POINTS")[0].replace("calculation='scf'", "calculation='bands'")
    text += "K_POINTS crystal\n%d\n" % len(points) + "".join("%.10f %.10f %.10f 1\n" % tuple(p) for p in points)
    (d / "bands.in").write_text(text)
    with open(d / "bands.in") as i, open(d / "bands.out", "w") as o:
        subprocess.run(["pw.x"], stdin=i, stdout=o, stderr=subprocess.STDOUT, cwd=d, check=True)
    out = ET.parse(d / "x.save" / "data-file-schema.xml").getroot().find("output")
    levels = [numbers(k.find("eigenvalues").text) for k in out.findall("band_structure/ks_energies")]
    if len(levels) != len(points):
        raise SystemExit("pw.x wrote %d k-points for %d" % (len(levels), len(points)))
    result.update(path=L_G_X, path_bands=BANDS, qe_bands_input=text.replace(str(pseudo), "PSEUDODOJO"),
                  path_reference=[dict(k=p, hartree=e) for p, e in zip(points, levels)])
    target.write_text(json.dumps({"comment": "pw.x, made by make_bands_reference.py; Hartree", "si_pbe": result}, indent=1) + "\n")


if __name__ == "__main__":
    main()
