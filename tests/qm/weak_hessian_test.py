#!/usr/bin/env python3
"""The analytic DFT Hessian holds the grid still. Where that would decide a
frequency (a van der Waals pair, a heavy atom) the run must take finite
differences; an ordinary bond must keep the analytic Hessian.

usage: weak_hessian_test.py ECCE-QM [BASISDIR]
"""
import os
import subprocess
import sys
import tempfile

CASES = [  # name, method lines, basis, atoms (angstrom), finite differences?, lowest frequency, tolerance (cm-1)
    ("Ar2", "method b3lyp\ndispersion d3bj", "def2-TZVP", [("Ar", 0, 0, 0), ("Ar", 0, 0, 3.7808824566)], True, 32.7, 1.5),
    ("CuH", "method b3lyp", "6-31GS", [("Cu", 0, 0, 0), ("H", 0, 0, 1.4636)], True, None, 0),
    ("N2", "method b3lyp", "6-31GS", [("N", 0, 0, 0), ("N", 0, 0, 1.1055)], False, None, 0),
]


def main():
    exe = os.path.abspath(sys.argv[1])
    env = dict(os.environ)
    env.pop("ECCE_QM_NUMERIC_HESSIAN", None)
    if len(sys.argv) > 2:
        env["ECCE_BASIS_DIR"] = os.path.abspath(sys.argv[2])
    bad = 0
    for name, head, basis, atoms, numeric, want, tol in CASES:
        with tempfile.TemporaryDirectory() as d:
            path = os.path.join(d, "m.qmin")
            with open(path, "w") as f:
                f.write("%s\nbasis %s\nruntype frequency\ncharge 0\nmultiplicity 1\ngeometry\n" % (head, basis))
                f.write("".join("%s %.10f %.10f %.10f\n" % a for a in atoms) + "end\n")
            r = subprocess.run([exe, path], env=env, capture_output=True, text=True, cwd=d)
        block = r.stdout.partition("begin vibrations")[2].partition("end vibrations")[0]
        freq = [f for f in (float(l.split()[1]) for l in block.splitlines()[1:] if l.strip()) if f]
        gave_up = "analytic Hessian unavailable" in r.stderr
        ok = len(freq) == 1 and gave_up == numeric and (want is None or abs(freq[0] - want) < tol)
        bad += not ok
        print("%s %-4s %s, %s" % ("ok  " if ok else "FAIL", name, freq, "finite differences" if gave_up else "analytic"), flush=True)
    return bad != 0


if __name__ == "__main__":
    sys.exit(main())
