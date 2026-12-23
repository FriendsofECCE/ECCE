#!/usr/bin/env python3
"""Makes dos_reference.json: the density of states of Si and Al from dos.x, after
an SCF and calculation='nscf' on the grid of 'dos_grid', as ecce-pw does.  Once
with a Gaussian at each level and once with linear tetrahedra.

usage: make_dos_reference.py PSEUDODOJO_DIR WORK_DIR OUT.json
"""
import json
import subprocess
import sys
from pathlib import Path

from make_metals_reference import CASES as METALS
from make_scf_reference import CASES, qe_input, run

STEP, WIDTH = 0.01, 0.2          # eV
RYDBERG = 13.605693122994
DOS = {"si_pbe": (dict(CASES["si_pbe"], bands=5), 10, 8, (-10, 16)),
       "al_cold": (METALS["al_cold"], 12, 8, (-8, 20))}


def main():
    pseudo, work, target = (Path(a).resolve() for a in sys.argv[1:4])
    cases = {}
    for name, (c, n, bands, (low, high)) in DOS.items():
        result = run(name, c, pseudo, work)              # leaves the density in x.save
        d = work / name

        def program(exe, step, text):
            (d / (step + ".in")).write_text(text)
            with open(d / (step + ".in")) as i, open(d / (step + ".out"), "w") as o:
                subprocess.run([exe], stdin=i, stdout=o, stderr=subprocess.STDOUT, cwd=d, check=True)

        text = qe_input({k: v for k, v in dict(c, bands=bands).items() if k not in ("smearing", "width")}, pseudo / c["functional"])
        text = text.split("K_POINTS")[0].replace("calculation='scf'", "calculation='nscf'").replace("occupations='fixed'", "occupations='tetrahedra_lin'")
        if "nscf" not in text or "tetrahedra_lin" not in text:
            raise SystemExit("the input of make_scf_reference.py has changed: no nscf input made")
        program("pw.x", "nscf", text + "K_POINTS automatic\n%d %d %d 0 0 0\n" % (n, n, n))
        result["dos_input"] = "dos yes\ndos_grid %d %d %d\ndos_bands %d\ndos_step %g ev\ndos_width %g ev\n" % (n, n, n, bands, STEP, WIDTH)
        for method, how in (("gaussian", "bz_sum='smearing', ngauss=0, degauss=%.10f" % (WIDTH / RYDBERG)),
                            ("tetrahedra", "bz_sum='tetrahedra_lin'")):
            program("dos.x", method, "&dos\n  prefix='x', outdir='./', fildos='%s.dos', DeltaE=%g, Emin=%g, Emax=%g, %s\n/\n"
                    % (method, STEP, low, high, how))
            rows = [[float(x) for x in line.split()[:3]] for line in (d / (method + ".dos")).read_text().splitlines() if not line.lstrip().startswith("#")]
            if len(rows) < 1000:
                raise SystemExit("dos.x wrote %d energies" % len(rows))
            result[method] = rows
        cases[name] = result
    target.write_text(json.dumps({"comment": "dos.x, made by make_dos_reference.py; eV, states per eV, states", "cases": cases}) + "\n")


if __name__ == "__main__":
    main()
