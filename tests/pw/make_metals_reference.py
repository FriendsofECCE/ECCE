#!/usr/bin/env python3
"""Makes metals_reference.json: SCF of metals with smearing from pw.x.

usage: make_metals_reference.py PSEUDODOJO_DIR WORK_DIR OUT.json [CASE ...]

As make_scf_reference.py, with the smearing (its Quantum ESPRESSO name), its
width in Ry, and the Fermi level.
"""
from make_scf_reference import fcc, make

AL = dict(functional="pbe", lattice=fcc(7.63), atoms=[["Al", 0, 0, 0]], cutoff=30, grid=[6, 6, 6],
          shift=[0.5, 0.5, 0.5], bands=7)
NA = dict(functional="pbe", lattice=[[-3.96, 3.96, 3.96], [3.96, -3.96, 3.96], [3.96, 3.96, -3.96]],
          atoms=[["Na", 0, 0, 0]], cutoff=60, grid=[4, 4, 4], shift=[0, 0, 0], bands=9)
CU = dict(functional="pbe", lattice=fcc(6.83), atoms=[["Cu", 0, 0, 0]], cutoff=90, grid=[4, 4, 4],
          shift=[0.5, 0.5, 0.5], bands=14)
CASES = {
    "al_gaussian": dict(AL, smearing="gaussian", width=0.02),
    "al_cold": dict(AL, smearing="marzari-vanderbilt", width=0.02),
    "al_mp": dict(AL, smearing="methfessel-paxton", width=0.02),
    "al_cold_wide": dict(AL, smearing="marzari-vanderbilt", width=0.08),
    "na_cold": dict(NA, smearing="marzari-vanderbilt", width=0.02),
    "cu_cold": dict(CU, smearing="marzari-vanderbilt", width=0.02),
}

if __name__ == "__main__":
    make(CASES)
