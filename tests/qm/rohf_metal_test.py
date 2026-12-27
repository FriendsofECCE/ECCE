#!/usr/bin/env python3
"""qm_rohf_metal (#1546): the restricted open shell of a high-spin metal ion
converges, to an energy at or above the unrestricted one, with <S2> exact.

    rohf_metal_test.py ECCE_QM_EXE

[Fe(H2O)6]3+ (sextet) HF/def2-SVP: with open-open = Fa while iterating, the
singly occupied d lay below the ligands' doubly occupied orbitals, aufbau filled
them twice and the energy went tens of hartree up and down for 200 cycles.
"""
import os, re, subprocess, sys, tempfile

R = 2.02
AQUA = [("Fe", 0, 0, 0)]
for v in ((1, 0, 0), (-1, 0, 0), (0, 1, 0), (0, -1, 0), (0, 0, 1), (0, 0, -1)):
    o = [R * x for x in v]
    AQUA.append(("O", *o))
    # hydrogens in the plane of the bond and the next axis, 0.96 A, 127 degrees
    w = (v[1] != 0, v[2] != 0, v[0] != 0)
    for s in (1, -1):
        AQUA.append(("H", *[o[i] + 0.58 * v[i] + s * 0.77 * w[i] for i in range(3)]))


def run(exe, method):
    with tempfile.TemporaryDirectory() as d:
        deck = os.path.join(d, "a.qm")
        with open(deck, "w") as f:
            f.write("charge 3\nmultiplicity 6\nmethod %s\nbasis def2-SVP\nmaxiter 60\nlocalise false\nruntype energy\ngeometry\n" % method)
            f.write("".join("%s %.6f %.6f %.6f\n" % a for a in AQUA) + "end\n")
        p = subprocess.run([exe, deck], capture_output=True, text=True)
    g = lambda k: (re.search(r"^%s\s+(\S+)" % k, p.stdout, re.M) or [0, None])[1]
    return g("converged"), float(g("energy_total") or "nan"), float(g("s2") or g("s_squared") or "nan")


ro, u = run(sys.argv[1], "rohf"), run(sys.argv[1], "uhf")
ok = ro[0] == "yes" and u[0] == "yes" and u[1] - 1e-6 <= ro[1] < u[1] + 0.05 and abs(ro[2] - 8.75) < 1e-6
print("%s ROHF %s %.6f <S2> %s, UHF %s %.6f" % ("ok  " if ok else "FAIL", ro[0], ro[1], ro[2], u[0], u[1]))
sys.exit(not ok)
