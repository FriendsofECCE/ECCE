#!/usr/bin/env python3
"""Makes spin_reference.json: spin-polarised runs of pw.x (nspin=2) for run_tests.py spin_reference.

usage: make_spin_reference.py PSEUDODOJO_DIR WORK_DIR OUT.json [CASE ...]
"""
import make_scf_reference as scf
from make_scf_reference import fcc

BCC = [[-2.71, 2.71, 2.71], [2.71, -2.71, 2.71], [2.71, 2.71, -2.71]]
COLD = dict(smearing="marzari-vanderbilt", width=0.02)
O2 = dict(functional="pbe", lattice=[[10, 0, 0], [0, 9, 0], [0, 0, 9]], atoms=[["O", -0.115, 0, 0], ["O", 0.125, 0, 0]],
          cutoff=60, grid=[1, 1, 1], shift=[0, 0, 0], bands=8, forces=True)
CASES = {
    "fe": dict(COLD, functional="pbe", lattice=BCC, atoms=[["Fe", 0, 0, 0]], cutoff=80, grid=[8, 8, 8], shift=[.5, .5, .5],
               bands=12, start={"Fe": 3}, forces=True),
    "fe_fixed": dict(COLD, functional="pbe", lattice=BCC, atoms=[["Fe", 0, 0, 0]], cutoff=80, grid=[4, 4, 4], shift=[.5, .5, .5],
                     bands=12, start={"Fe": 3}, total=2.2),
    "o2": dict(O2, start={"O": 1}, total=2),
    "al": dict(COLD, functional="pbe", lattice=fcc(7.65), atoms=[["Al", 0, 0, 0]], cutoff=30, grid=[6, 6, 6], shift=[0, 0, 0],
               bands=6, start={"Al": 1}, forces=True),
}
VALENCE = {"Fe": 16, "O": 6, "Al": 3}
scf.MASS["Fe"] = 55.845

if __name__ == "__main__":
    plain = scf.qe_input

    def with_spin(c, folder):
        # pw.x takes the start moment as a part of the valence electrons.
        kinds = list(dict.fromkeys(a[0] for a in c["atoms"]))
        spin = "nspin=2" + "".join(", starting_magnetization(%d)=%.8f" % (i + 1, c["start"][k] / VALENCE[k]) for i, k in enumerate(kinds))
        if "total" in c:
            spin += ", tot_magnetization=%g" % c["total"]
        return plain(c, folder).replace("nosym=.true.", "nosym=.true., " + spin)

    scf.qe_input = with_spin
    scf.make(CASES)
