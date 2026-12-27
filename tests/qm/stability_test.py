#!/usr/bin/env python3
"""qm_stability (#1546): beyond Ar a converged SCF is checked for stability and
followed downhill.

    stability_test.py ECCE_QM_EXE

NiO triplet UHF/def2-SVP at 1.63 A: the ADIIS start settles on a saddle point
0.050 Eh above the solution -1581.334815 Eh.  The start without ADIIS, run when
the first is in doubt, or the check followed downhill must reach the solution,
and the check must then find it stable (no negative eigenvalue).
"""
import os, re, subprocess, sys, tempfile


def run(exe, env):
    with tempfile.TemporaryDirectory() as d:
        deck = os.path.join(d, "a.qm")
        with open(deck, "w") as f:
            f.write("charge 0\nmultiplicity 3\nmethod uhf\nbasis def2-SVP\nmaxiter 200\nlocalise false\nruntype energy\n"
                    "geometry\nNi 0 0 0\nO 0 0 1.63\nend\n")
        p = subprocess.run([exe, deck], capture_output=True, text=True, env=dict(os.environ, **env))
    g = lambda k: (re.search(r"^%s\s+(.+)$" % k, p.stdout, re.M) or [0, ""])[1]
    return g("converged"), float(g("energy_total") or "nan"), g("scf_stability")


want = -1581.334815
on, off = run(sys.argv[1], {}), run(sys.argv[1], {"ECCE_QM_STABILITY": "off"})
eigen = re.search(r"eigenvalue (-?[\d.]+)", on[2])
ok = on[0] == "yes" and abs(on[1] - want) < 1e-5 and ("lower was found" in on[2] or (eigen and float(eigen.group(1)) > 0))
print("%s with the check %.6f (%s); without the check %.6f" % ("ok  " if ok else "FAIL", on[1], on[2], off[1]))
sys.exit(not ok)
