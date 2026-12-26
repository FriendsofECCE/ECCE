#!/usr/bin/env python3
"""Analytic against numerical frequencies for linear molecules, where blocks of
the density vanish by symmetry and must not be screened away with the Fock
derivatives, in three orientations and with one to four threads.

usage: linear_hessian_test.py ECCE-QM [BASISDIR]
"""
import math
import os
import re
import subprocess
import sys
import tempfile

LIMIT = 1.0  # cm-1
# The analytic Hessian leaves out the motion of the DFT grid, which shows when
# the molecule is not along an axis of the grid.
LIMIT_TILTED_GRID = 4.0
MOLECULES = {  # atoms along the axis, angstrom
    "CO2": [("O", -1.1879), ("C", 0.0), ("O", 1.1879)],
    "CS2": [("S", -1.52), ("C", 0.0), ("S", 1.52)],
    "C3O2": [("O", -2.42), ("C", -1.26), ("C", 0.0), ("C", 1.26), ("O", 2.42)],
    "C2H2": [("H", -1.665), ("C", -0.60), ("C", 0.60), ("H", 1.665)],
    "N2O": [("N", -1.13), ("N", 0.0), ("O", 1.19)],
}
S = 1 / math.sqrt(3)
AXES = {"z": (0, 0, 1), "x": (1, 0, 0), "diagonal": (S, S, S)}


def run(exe, atoms, method, threads, numeric=False):
    text = "method %s\nbasis STO-3G\nruntype frequency\ncharge 0\nmultiplicity 1\ngeometry\n" % method
    text += "".join("%s %.12f %.12f %.12f\n" % a for a in atoms) + "end\n"
    env = dict(os.environ, OMP_NUM_THREADS=str(threads))
    env.pop("ECCE_QM_NUMERIC_HESSIAN", None)
    if numeric:
        env["ECCE_QM_NUMERIC_HESSIAN"] = "1"
    with tempfile.TemporaryDirectory() as d:
        path = os.path.join(d, "m.qmin")
        with open(path, "w") as f:
            f.write(text)
        done = subprocess.run([exe, path], env=env, capture_output=True, text=True, cwd=d)
    out = done.stdout
    block = out.partition("begin vibrations")[2].partition("end vibrations")[0]
    freq = [float(l.split()[1]) for l in block.splitlines()[1:] if l.strip()]
    gibbs = re.search(r"^gibbs_energy (\S+)", out, re.M)
    return [f for f in freq if f], "analytic Hessian unavailable" in done.stderr, gibbs.group(1) if gibbs else None


def main():
    exe = os.path.abspath(sys.argv[1])
    if len(sys.argv) > 2:
        os.environ["ECCE_BASIS_DIR"] = os.path.abspath(sys.argv[2])
    most = min(4, os.cpu_count() or 1)
    bad = 0

    def check(ok, what):
        nonlocal bad
        bad += not ok
        if not ok:
            print("FAIL " + what)

    for method in ("rhf", "b3lyp"):
        for name, line in MOLECULES.items():
            worst = 0.0
            ref = None
            for axis, u in AXES.items():
                dft = method != "rhf"
                # The screening is the same with DFT, which is slow: three
                # molecules along z, and one turned against the grid.
                if dft and (name not in ("CO2", "CS2", "N2O") or axis == "x" or (axis == "diagonal" and name != "CO2")):
                    continue
                atoms = [(s, u[0] * z, u[1] * z, u[2] * z) for s, z in line]
                if ref is None or dft:
                    ref = run(exe, atoms, method, most, True)[0]
                if not ref:
                    print("FAIL no numerical frequencies for %s" % name)
                    return True
                for t in (1, 3) if dft else (1, 2, 3, 4):
                    got, note, _ = run(exe, atoms, method, t)
                    what = "%s %s along %s, %d threads" % (method, name, axis, t)
                    check(not note, what + ": the analytic Hessian was given up")
                    check(len(got) == len(ref) == 3 * len(atoms) - 5, what + ": %d and %d frequencies" % (len(got), len(ref)))
                    d = max([abs(a - b) for a, b in zip(got, ref)] or [math.inf])
                    worst = max(worst, d)
                    check(d < (LIMIT_TILTED_GRID if dft and axis == "diagonal" else LIMIT), what + ": %.2f cm-1 from the numerical one" % d)
            if ref is None:
                continue
            print("%-6s %-5s largest difference %.3f cm-1" % (method, name, worst), flush=True)

    # Rounding in the coordinates must not make a linear molecule a bent one.
    for axis, side in (("z", (1, 0, 0)), ("x", (0, 1, 0)), ("diagonal", (1, 0, 0))):
        gibbs = []
        for off in (0.0, 1e-9, 1e-6):
            atoms = [(s,) + tuple(AXES[axis][k] * z + (off * side[k] if i else 0) for k in range(3))
                     for i, (s, z) in enumerate(MOLECULES["CO2"])]
            freq, _, g = run(exe, atoms, "rhf", 1)
            check(len(freq) == 4, "CO2 along %s, atoms %g off the axis: %d frequencies" % (axis, off, len(freq)))
            gibbs.append(float(g) if g else math.nan)
        check(max(gibbs) - min(gibbs) < 1e-6, "CO2 along %s: Gibbs energies %s" % (axis, gibbs))
    print("linear_hessian_test: %s" % ("%d failed" % bad if bad else "passed"))
    return bad != 0


if __name__ == "__main__":
    sys.exit(main())
