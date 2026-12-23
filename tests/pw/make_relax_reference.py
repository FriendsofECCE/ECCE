#!/usr/bin/env python3
"""Makes relax_reference.json: relaxed atoms and cells from pw.x (relax, vc-relax).

usage: make_relax_reference.py PSEUDODOJO_DIR WORK_DIR OUT.json [CASE ...]

As make_scf_reference.py; the limits are tighter than run_tests.py compares.
"""
from make_scf_reference import cubic, fcc, make

SI2 = dict(functional="pbe", cutoff=36, grid=[2, 2, 2], shift=[0, 0, 0], bands=5)
AL = dict(functional="pbe", cutoff=30, smearing="marzari-vanderbilt", width=0.02)
CASES = {
    "si2_relax": dict(SI2, relax="relax", lattice=fcc(10.33), atoms=[["Si", 0, 0, 0], ["Si", 0.27, 0.24, 0.255]]),
    "al4_relax": dict(AL, relax="relax", lattice=cubic(7.63), grid=[3, 3, 3], shift=[0, 0, 0], bands=12,
                      atoms=[["Al", 0.03, 0.01, -0.02], ["Al", 0, .5, .5], ["Al", .5, 0, .5], ["Al", .5, .5, 0]]),
    # The shifted grid lacks the cubic symmetry, so that the atoms do not end at round numbers.
    "si2_low": dict(SI2, relax="relax", lattice=[[7.1, 0.3, -0.2], [2.9, 6.8, 0.4], [3.3, 2.1, 6.5]], shift=[0, 0.5, 0],
                    atoms=[["Si", 0.03, 0.01, -0.02], ["Si", 0.27, 0.24, 0.27]]),
    "si2_cell": dict(SI2, relax="vc-relax", lattice=[[0.1, 5.2, 5.05], [5.2, 0.05, 5.4], [5.3, 5.2, -0.1]],
                     atoms=[["Si", 0, 0, 0], ["Si", 0.26, 0.24, 0.255]]),
    "si2_50kbar": dict(SI2, relax="vc-relax", pressure=50, lattice=fcc(10.5), atoms=[["Si", 0, 0, 0], ["Si", 0.25, 0.25, 0.25]]),
    "al_cell": dict(AL, relax="vc-relax", lattice=fcc(7.8), grid=[4, 4, 4], shift=[0, 0, 0], bands=6, atoms=[["Al", 0, 0, 0]]),
}

if __name__ == "__main__":
    make({name: dict(c, forces=True) for name, c in CASES.items()})
