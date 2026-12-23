#!/usr/bin/env python3
"""Find and Clean on molecules for which the Fortran takes wrong axes (#1475).

    wrong_axes_test.py --impl DIR     directory of autosym_cpp, cleansym_cpp, symops_cpp

For each molecule in wrong_axes.txt autosym_cpp must give the true group in a
frame where its operations hold, and Clean must then hardly move an atom. Clean
must refuse a group that would move an atom far, and still take one that moves
atoms by a few hundredths of an Angstrom.
"""
import argparse
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import compare_random as C
import symref as S

THRESHOLD = 0.01


def molecules():
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "wrong_axes.txt")
    with open(path) as f:
        lines = [l.split() for l in f if not l.startswith("#")]
    while lines:
        group, fortran, count = lines.pop(0)
        atoms = [[t, int(z), [float(v) for v in xyz]]
                 for t, z, *xyz in lines[:int(count)]]
        del lines[:int(count)]
        yield group, fortran, atoms


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--impl", required=True)
    a = ap.parse_args()
    failures = []

    def check(ok, what):
        print("%s %s" % ("ok  " if ok else "FAIL", what))
        if not ok:
            failures.append(what)

    def clean(atoms, group):
        rc, out = C.run(C.program(a.impl, "cleansym_cpp"),
                        C.deck(atoms, THRESHOLD, group, tags=False))
        return rc, None if rc else S.parse_output("cleansym", out)["xyz"], out

    for group, fortran, atoms in molecules():
        name = "%s, %d atoms, by the Fortran %s" % (group, len(atoms), fortran)
        found = S.parse_output("autosym", C.run(
            C.program(a.impl, "autosym_cpp"), C.deck(atoms, THRESHOLD))[1])
        check(found["group"] == group, "%s: found %s" % (name, found["group"]))
        ops = C.operations(a.impl, "symops_cpp", found["group"])
        check(C.holds(ops, atoms, found["xyz"], THRESHOLD), name + ": operations hold")
        check(C.stretch([p for _, _, p in atoms], found["xyz"]) < 1e-6,
              name + ": same shape")
        framed = [[t, z, p] for (t, z, _), p in zip(atoms, found["xyz"])]
        rc, xyz, _ = clean(framed, found["group"])
        check(rc == 0 and C.farthest(found["xyz"], xyz) < THRESHOLD,
              name + ": Clean keeps the atoms")
        if group == "OH":   # not turned to the frame of the group
            rc, _, out = clean(atoms, group)
            check(rc == 4 and not out, name + ": Clean refuses the wrong frame")

    rough = [["O", 8, [0.0, 0.0, 0.05]], ["H", 1, [0.80, 0.0, -0.55]],
             ["H", 1, [-0.74, 0.0, -0.60]]]
    rc, xyz, _ = clean(rough, "C2V")
    check(rc == 0 and math.isclose(xyz[1][0], 0.77) and math.isclose(xyz[2][0], -0.77),
          "Clean still makes a rough C2V water symmetric")
    print("%d failed" % len(failures))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
