#!/usr/bin/env python3
"""Analytic against numerical frequencies where the DFT grid's own motion with
the atoms decides: a van der Waals pair, whose force constant is smaller than
the error of a grid held still, and a heavy atom with a light one.

usage: weak_hessian_test.py ECCE-QM [BASISDIR]
"""
import os
import subprocess
import sys
import tempfile

R = 3.7908
CASES = [  # name, method lines, basis, atoms (angstrom), largest difference (cm-1)
    ("Ar2", "method b3lyp\ndispersion d3bj", "def2-SVP", [("Ar", 0, 0, 0), ("Ar", 0, 0, R)], 0.5),
    ("Ar2 tilted", "method b3lyp\ndispersion d3bj", "def2-SVP", [("Ar", 0, 0, 0), ("Ar", 0.48 * R, 0.6 * R, 0.64 * R)], 0.5),
    ("CuH", "method b3lyp", "6-31GS", [("Cu", 0, 0, 0), ("H", 0, 0, 1.4636)], 0.5),
]


def run(exe, head, basis, atoms, numeric):
    text = "%s\nbasis %s\nruntype frequency\ncharge 0\nmultiplicity 1\ngeometry\n" % (head, basis)
    text += "".join("%s %.10f %.10f %.10f\n" % a for a in atoms) + "end\n"
    env = dict(os.environ)
    env.pop("ECCE_QM_NUMERIC_HESSIAN", None)
    if numeric:
        env["ECCE_QM_NUMERIC_HESSIAN"] = "1"
    with tempfile.TemporaryDirectory() as d:
        path = os.path.join(d, "m.qmin")
        with open(path, "w") as f:
            f.write(text)
        out = subprocess.run([exe, path], env=env, capture_output=True, text=True, cwd=d).stdout
    block = out.partition("begin vibrations")[2].partition("end vibrations")[0]
    freq = [float(l.split()[1]) for l in block.splitlines()[1:] if l.strip()]
    return [f for f in freq if f], "hessian_note" in out


def main():
    exe = os.path.abspath(sys.argv[1])
    if len(sys.argv) > 2:
        os.environ["ECCE_BASIS_DIR"] = os.path.abspath(sys.argv[2])
    bad = 0
    for name, head, basis, atoms, limit in CASES:
        ref, _ = run(exe, head, basis, atoms, True)
        got, given_up = run(exe, head, basis, atoms, False)
        ok = len(ref) == len(got) == 1 and not given_up and abs(ref[0] - got[0]) < limit
        bad += not ok
        print("%s %-10s numerical %s, analytic %s%s" % ("ok  " if ok else "FAIL", name, ref, got,
                                                       " (analytic given up)" if given_up else ""), flush=True)
    return bad != 0


if __name__ == "__main__":
    sys.exit(main())
