#!/usr/bin/env python3
"""Find on cubic molecules in many orientations (#1475).

    cubic_molecules_test.py --impl DIR     directory of autosym_cpp, symops_cpp

The Fortran finds some orientations of these as C1. autosym_cpp must give the
true group in every one, in a frame where its operations hold, with the shape
unchanged. An icosahedral molecule is IH (point_groups_test.py). Molecules with three
equal moments of inertia but no cubic group must stay C1.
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
CHARGE = {"H": 1, "C": 6, "N": 7, "O": 8, "Si": 14, "P": 15, "Au": 79}
# One atom of each kind, in the frame of the group.
MOLECULES = [
    ("adamantane", "TD", [("C", .889, .889, .889), ("C", 1.78, 0, 0),
                          ("H", 1.518, 1.518, 1.518), ("H", 2.42, .63, .63)]),
    ("hexamethylenetetramine", "TD", [("N", .866, .866, .866), ("C", 1.68, 0, 0),
                                      ("H", 2.32, .63, .63)]),
    ("P4O6", "TD", [("P", 1.04, 1.04, 1.04), ("O", 1.85, 0, 0)]),
    ("P4O10", "TD", [("P", .97, .97, .97), ("O", 1.8, 0, 0), ("O", 1.796, 1.796, 1.796)]),
    ("cubane", "OH", [("C", .785, .785, .785), ("H", 1.41, 1.41, 1.41)]),
    ("Si8O12H8", "OH", [("Si", 1.55, 1.55, 1.55), ("H", 2.4, 2.4, 2.4),
                        ("O", 1.85, 1.85, 0)]),
    ("Au13", "OH", [("Au", 0, 0, 0), ("Au", 2.04, 2.04, 0)]),
    ("snub cube C24", "O", [("C", 1.485, .8085, 2.728)]),
]


def c60():
    """C60, whose twofold axes lie on x, y and z."""
    g = (1 + math.sqrt(5)) / 2
    atoms = set()
    for v in ((0, 1, 3 * g), (1, 2 + g, 2 * g), (g, 2, 2 * g + 1)):
        for k in range(3):
            for s in range(8):
                atoms.add(tuple(.72 * v[(k + i) % 3] * (-1 if s >> i & 1 else 1) + 0.0
                                for i in range(3)))
    return [["C", 6, list(p)] for p in sorted(atoms)]


def twisted_cubane():
    """C8H8 with the H cube turned by 5 degrees about a fourfold axis: D4."""
    atoms = []
    for s in range(8):
        x, y, z = (1 if s >> i & 1 else -1 for i in range(3))
        c, d = math.cos(math.radians(5)), math.sin(math.radians(5))
        atoms.append(["C", 6, [.785 * x, .785 * y, .785 * z]])
        atoms.append(["H", 1, [1.41 * (c * x - d * y), 1.41 * (d * x + c * y), 1.41 * z]])
    return atoms


def bipyramid():
    """Seven like atoms in D5h, the axial ones where all moments are equal."""
    ring = [["C", 6, [1.5 * math.cos(.4 * math.pi * k), 1.5 * math.sin(.4 * math.pi * k), 0.0]]
            for k in range(5)]
    return ring + [["C", 6, [0.0, 0.0, s * 1.5 * math.sqrt(1.25)]] for s in (1, -1)]


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--impl", required=True)
    ap.add_argument("--turns", type=int, default=40, help="orientations per molecule")
    a = ap.parse_args()
    table = {g: C.operations(a.impl, "symops_cpp", g) for g in ("T", "TH", "TD", "O", "OH", "IH", "C1")}

    cases = []
    for name, group, kinds in MOLECULES:
        atoms = []
        for tag, *xyz in kinds:
            for op in table[group]:
                image = C.apply(op, xyz)
                if all(math.dist(image, b[2]) > 1e-3 for b in atoms):
                    atoms.append([tag, CHARGE[tag], image])
        cases.append((name, group, atoms))
    cases += [("C60", "IH", c60()), ("twisted cubane", "C1", twisted_cubane()),
              ("pentagonal bipyramid", "C1", bipyramid())]

    rng, failed = random.Random(1475), 0
    for name, group, atoms in cases:
        wrong = {}
        for _ in range(a.turns):
            atoms = C.turned(rng, atoms)
            rng.shuffle(atoms)
            rc, out = C.run(C.program(a.impl, "autosym_cpp"), C.deck(atoms, THRESHOLD))
            found = S.parse_output("autosym", out) if rc == 0 else {"group": "status %d" % rc}
            why = ""
            if found["group"] != group:
                why = found["group"]
            elif not C.holds(table[group], atoms, found["xyz"], THRESHOLD):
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
