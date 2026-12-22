#!/usr/bin/env python3
"""Find gives the full group in every orientation and atom order (#1478).

    point_groups_test.py --impl DIR     directory of autosym_cpp, symops_cpp

The Fortran looks for vertical mirror planes only through or across the first
atom off the axis, and gives C3 for (CH3)3CCl in half of the cases; it misses
most twofold axes across the main one and names some C2h molecules D1D.
autosym_cpp must give the true group in every one, in a frame where its
operations hold, with the shape unchanged. The last molecules have only the lower
symmetry and must keep it.
"""
import argparse
import math
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import compare_random as C
import symref as S

THRESHOLD = 0.01
CHARGE = {"H": 1, "C": 6, "N": 7, "O": 8, "B": 5, "F": 9, "Cl": 17, "Fe": 26,
          "Co": 27, "Br": 35, "Pt": 78}


def ring(tag, n, r, z=0.0, *phases):
    """n atoms about z at each of the phases, in degrees."""
    return [(tag, r * math.cos(math.radians(p + 360.0 * k / n)),
             r * math.sin(math.radians(p + 360.0 * k / n)), z)
            for p in phases or (0.0,) for k in range(n)]


def crossed(tag, n, r, z, phase):
    """An orbit of Dn, with a twofold axis on x."""
    return ring(tag, n, r, z, phase) + ring(tag, n, r, -z, -phase)


def butyl_chloride(turn):
    """(CH3)3CCl with every methyl group turned by the same angle."""
    atoms = [("Cl", 0, 0, 1.83), ("C", 0, 0, 0)] + ring("C", 3, 1.45, -.45)
    tilt = math.atan2(-.45, 1.45)
    for k in range(3):   # the H atoms about the C-C bond, then turned about z
        a = math.radians(120 * k + turn)
        x, y, z = 1.53 + .36, 1.03 * math.sin(a), 1.03 * math.cos(a)
        x, z = (x * math.cos(tilt) - z * math.sin(tilt),
                x * math.sin(tilt) + z * math.cos(tilt))
        atoms += ring("H", 3, math.hypot(x, y), z, math.degrees(math.atan2(y, x)))
    return atoms


def ethane(twist):
    return (ring("C", 1, 0, .77) + ring("C", 1, 0, -.77) +
            ring("H", 3, 1.02, 1.16) + ring("H", 3, 1.02, -1.16, twist))


def ferrocene(twist):
    return [("Fe", 0, 0, 0)] + [
        a for tag, r in (("C", 1.21), ("H", 2.29))
        for a in ring(tag, 5, r, 1.66) + ring(tag, 5, r, -1.66, twist)]


# Angles off the half degrees at which the Fortran tries twofold axes.
MOLECULES = [
    ("H2O", "C2V", [("O", 0, 0, 0), ("H", .757, 0, .587), ("H", -.757, 0, .587)]),
    ("H2O2", "C2", [("O", .73, 0, 0), ("O", -.73, 0, 0),
                    ("H", .9, .8, .5), ("H", -.9, -.8, .5)]),
    ("NH3", "C3V", [("N", 0, 0, 0)] + ring("H", 3, .94, .38)),
    ("(CH3)3CCl", "C3V", butyl_chloride(0)),
    ("ferrocene, staggered", "D5D", ferrocene(36)),
    ("ferrocene, eclipsed", "D5H", ferrocene(0)),
    ("benzene", "D6H", ring("C", 6, 1.39) + ring("H", 6, 2.48)),
    ("allene", "D2D", [("C", 0, 0, z) for z in (-1.31, 0, 1.31)] +
     ring("H", 2, .93, 1.87) + ring("H", 2, .93, -1.87, 90)),
    ("BF3", "D3H", [("B", 0, 0, 0)] + ring("F", 3, 1.31)),
    ("PtCl4 2-", "D4H", [("Pt", 0, 0, 0)] + ring("Cl", 4, 2.31)),
    ("porphine-like core", "D4H", [("Fe", 0, 0, 0)] + ring("N", 4, 2.0) +
     ring("C", 4, 3.05, 0, 21.2, -21.2) + ring("C", 4, 4.3, 0, 8.7, -8.7) + ring("C", 4, 3.4, 0, 45)),
    ("Co(en)3 3+", "D3", [("Co", 0, 0, 0)] + crossed("N", 3, 1.63, 1.14, 25.2) +
     crossed("C", 3, 2.76, .35, 13.7) + crossed("H", 3, 3.3, 1.3, 9.3) +
     crossed("H", 3, 3.6, -.3, 21.2)),
    ("trans-dichloroethene", "C2H", [
        (t, s * x, s * y, 0) for t, x, y in (("C", .55, .37), ("Cl", 2.18, -.24), ("H", .56, 1.46))
        for s in (1, -1)]),
    ("1,2-dibromoethane, anti", "C2H", [
        (t, s * x, s * y, s * z) for t, x, y, z in (
            ("C", .63, .42, 0), ("Br", 2.38, -.37, 0), ("H", .57, 1.04, .89), ("H", .57, 1.04, -.89))
        for s in (1, -1)]),
    ("N2F4, anti", "C2H", [
        (t, s * x, s * y, s * z) for t, x, y, z in (
            ("N", .74, .11, 0), ("F", 1.24, -.54, 1.07), ("F", 1.24, -.54, -1.07))
        for s in (1, -1)]),
    ("ethane, staggered", "D3D", ethane(60)),
    ("ethane, twisted by 20.6 degrees", "D3", ethane(20.6)),
    # Only the lower symmetry.
    ("(CH3)3CCl, methyls turned by 10 degrees", "C3", butyl_chloride(10)),
    ("NH3, one bond 0.1 longer", "CS",
     [("N", 0, 0, 0), ("H", 1.033, 0, .417)] + ring("H", 3, .94, .38)[1:]),
    ("ferrocene, one C as N", "CS", [("N",) + a[1:] if i == 1 else a
                                     for i, a in enumerate(ferrocene(36))]),
]


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--impl", required=True)
    ap.add_argument("--turns", type=int, default=40, help="orientations per molecule")
    a = ap.parse_args()

    rng, failed = random.Random(1478), 0
    for name, group, kinds in MOLECULES:
        atoms = [[tag, CHARGE[tag], list(xyz)] for tag, *xyz in kinds]
        ops, wrong = C.operations(a.impl, "symops_cpp", group), {}
        for _ in range(a.turns):
            atoms = C.turned(rng, atoms)
            rng.shuffle(atoms)
            rc, out = C.run(C.program(a.impl, "autosym_cpp"), C.deck(atoms, THRESHOLD))
            found = S.parse_output("autosym", out) if rc == 0 else {"group": "status %d" % rc}
            why = ""
            if found["group"] != group:
                why = found["group"]
            elif not C.holds(ops, atoms, found["xyz"], THRESHOLD):
                why = "operations do not hold"
            elif C.stretch([p for _, _, p in atoms], found["xyz"]) > 1e-6:
                why = "shape changed"
            if why:
                wrong[why] = wrong.get(why, 0) + 1
        failed += bool(wrong)
        print("%s %s, %d atoms, %s %s" % ("FAIL" if wrong else "ok  ", name, len(atoms),
                                          group, wrong or ""))
    print("%d failed" % failed)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
