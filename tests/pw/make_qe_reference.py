#!/usr/bin/env python3
"""Makes qe_reference.json: the bare local potential of Si and Cu from Quantum
ESPRESSO.  make_qe_reference.py PSEUDO-DIR WORK-DIR; needs pw.x and pp.x."""
import json
import os
import subprocess
import sys

CASES = [
    dict(pseudo="pbe/Si.upf", el="Si", alat=10.26, ecutwfc=30.0, atoms=[[0, 0, 0], [0.25, 0.25, 0.25]]),
    dict(pseudo="lda/Si.upf", el="Si", alat=10.20, ecutwfc=30.0, atoms=[[0, 0, 0], [0.25, 0.25, 0.25]]),
    dict(pseudo="pbe/Cu.upf", el="Cu", alat=6.85, ecutwfc=40.0, atoms=[[0, 0, 0]]),
]


def run(program, text, work):
    r = subprocess.run([program], input=text, cwd=work, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                       universal_newlines=True)
    if "JOB DONE" not in r.stdout:
        sys.exit(r.stdout[-3000:])
    return r.stdout


def main(pseudo, work):
    cases = []
    os.makedirs(work, exist_ok=True)
    for n, c in enumerate(CASES):
        directory, name = os.path.split(os.path.join(os.path.abspath(pseudo), c["pseudo"]))
        # One iteration: the bare potential does not depend on the density.
        out = run("pw.x", """&control prefix='c%d', outdir='.', pseudo_dir='%s' /
&system ibrav=2, celldm(1)=%g, nat=%d, ntyp=1, ecutwfc=%g, occupations='smearing', degauss=0.02 /
&electrons electron_maxstep=1, scf_must_converge=.false. /
ATOMIC_SPECIES
%s 1.0 %s
ATOMIC_POSITIONS alat
%s
K_POINTS gamma
""" % (n, directory, c["alat"], len(c["atoms"]), c["ecutwfc"], c["el"], name,
            "\n".join("%s %g %g %g" % (c["el"], *t) for t in c["atoms"])), work)
        version = next(x for x in out.splitlines() if "Program PWSCF" in x).split()[2]
        run("pp.x", "&inputpp prefix='c%d', outdir='.', filplot='v%d', plot_num=2 /\n&plot iflag=-1 /\n" % (n, n), work)
        with open(os.path.join(work, "v%d" % n)) as f:
            lines = f.read().splitlines()
        grid = [int(x) for x in lines[1].split()]
        nx, ny, nz = grid[:3]
        words = " ".join(lines[4 + 1 + len(c["atoms"]):]).split()
        v = [float(x) for x in words[-nx * ny * nz:]]
        assert nx == ny == nz == grid[3] and len(v) == nx ** 3
        points = [[i % nx, i // nx % nx, i // nx ** 2, v[i]] for i in range(0, nx ** 3, nx ** 3 // 24 + 1)]
        cases.append(dict(pseudo=c["pseudo"], alat=c["alat"], ecutrho=4 * c["ecutwfc"], atoms=c["atoms"], grid=nx,
                          mean=sum(v) / len(v), points=points, limit=1e-6))
    with open("qe_reference.json", "w") as f:
        json.dump({"program": "Quantum ESPRESSO " + version, "units": "bohr, Rydberg", "cases": cases}, f, indent=1)


if __name__ == "__main__":
    main(*sys.argv[1:3])
