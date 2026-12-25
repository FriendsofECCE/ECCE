#!/usr/bin/env python3
"""A topology that includes a force field of GROMACS, on a computer without GROMACS
(#1146): the force field is on the compute machine, not a file the user forgot.
Usage: includes_nogmx_test.py GROMACS_INCLUDES"""
import os
import subprocess
import sys
import tempfile

with tempfile.TemporaryDirectory() as d:
    top = os.path.join(d, "topol.top")
    with open(top, "w") as f:
        f.write('#include "amber19sb.ff/forcefield.itp"\n#include "charmm27.ff/tip3p.itp"\n'
                '#include "topol_A.itp"\n#include "lost.itp"\n#include "my.ff/ions.itp"\n')
    with open(os.path.join(d, "topol_A.itp"), "w") as f:
        f.write("[ moleculetype ]\nA 3\n")
    env = {k: v for k, v in os.environ.items() if k not in ("GMXLIB", "GMXDATA")}
    env["PATH"] = d
    out = subprocess.run([sys.argv[1], top], env=env, stdout=subprocess.PIPE,
                         universal_newlines=True).stdout.splitlines()
want = ["file topol_A.itp", "system amber19sb.ff/forcefield.itp", "system charmm27.ff/tip3p.itp",
        "missing lost.itp", "missing my.ff/ions.itp"]
print("\n".join(out))
print("ok" if out == want else "FAIL, expected:\n" + "\n".join(want))
sys.exit(out != want)
