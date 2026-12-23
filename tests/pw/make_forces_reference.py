#!/usr/bin/env python3
"""Makes forces_reference.json: forces and stress from pw.x.

usage: make_forces_reference.py PSEUDODOJO_DIR WORK_DIR OUT.json [CASE ...]

As make_scf_reference.py; run_tests.py also takes its own cases from here.
"""
from make_scf_reference import cubic, fcc, make

CASES = {
    "si2_moved": dict(functional="pbe", lattice=fcc(10.33), atoms=[["Si", 0, 0, 0], ["Si", 0.27, 0.24, 0.255]],
                      cutoff=36, grid=[2, 2, 2], shift=[0.5, 0.5, 0.5], bands=5),
    "nacl_moved": dict(functional="pbe", lattice=fcc(10.75), atoms=[["Na", 0, 0, 0], ["Cl", 0.52, 0.49, 0.505]],
                       cutoff=88, grid=[2, 2, 2], shift=[0, 0, 0], bands=9),
    "al4_moved": dict(functional="pbe", lattice=cubic(7.63),
                      atoms=[["Al", 0.02, 0.01, -0.015], ["Al", 0, .5, .5], ["Al", .5, 0, .5], ["Al", .5, .5, 0]],
                      cutoff=30, grid=[2, 2, 2], shift=[0.5, 0.5, 0.5], bands=12, smearing="marzari-vanderbilt", width=0.02),
}

if __name__ == "__main__":
    make({name: dict(c, forces=True) for name, c in CASES.items()})
