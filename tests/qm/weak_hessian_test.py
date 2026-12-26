#!/usr/bin/env python3
"""Analytic against numerical frequencies where the DFT grid's own motion with
the atoms decides: a van der Waals pair, whose force constant is smaller than
the error of a grid held still, a heavy atom with a light one, and a radical
with a bend, where both spins and three atoms' grids count.

usage: weak_hessian_test.py ECCE-QM [BASISDIR]
"""
import os
import subprocess
import sys
import tempfile

CASES = [  # name, method lines, basis, multiplicity, atoms (angstrom), largest difference (cm-1)
    ("Ar2", "method b3lyp\ndispersion d3bj", "def2-TZVP", 1, [("Ar", 0, 0, 0), ("Ar", 0, 0, 3.7808824566)], 0.5),
    ("CuH", "method b3lyp", "6-31GS", 1, [("Cu", 0, 0, 0), ("H", 0, 0, 1.4636)], 0.5),
    ("NO2", "method upbe", "STO-3G", 2, [("N", 0, 0, 0), ("O", 1.10, 0.47, 0.05), ("O", -1.09, 0.47, 0)], 0.5),
]


def run(exe, head, basis, mult, atoms, numeric):
    text = "%s\nbasis %s\nruntype frequency\ncharge 0\nmultiplicity %d\ngeometry\n" % (head, basis, mult)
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
    for name, head, basis, mult, atoms, limit in CASES:
        ref, _ = run(exe, head, basis, mult, atoms, True)
        got, given_up = run(exe, head, basis, mult, atoms, False)
        ok = (len(ref) == len(got) == (3 if len(atoms) == 3 else 1) and not given_up and
              max(abs(a - b) for a, b in zip(ref, got)) < limit)
        bad += not ok
        print("%s %-10s numerical %s, analytic %s%s" % ("ok  " if ok else "FAIL", name, ref, got,
                                                       " (analytic given up)" if given_up else ""), flush=True)
    return bad != 0


if __name__ == "__main__":
    sys.exit(main())
