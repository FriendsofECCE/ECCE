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
CHARGE = {"He": 2, "U": 92, "H": 1, "C": 6, "N": 7, "O": 8, "B": 5, "F": 9, "Cl": 17, "Fe": 26,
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


PHI = (1 + 5 ** .5) / 2


def cyclic(x, y, z):
    return [(x, y, z), (z, x, y), (y, z, x)]


def signed(v):
    """v with every combination of signs, zero kept."""
    out = [()]
    for c in v:
        out = [o + (s * c,) for o in out for s in ((1, -1) if c else (1,))]
    return out


def orbit(v, scale):
    pts = {tuple(round(scale * c, 9) for c in q)
           for w in cyclic(*v) for q in signed(w)}
    return sorted(pts)


def shell(tag, v, scale):
    return [(tag,) + p for p in orbit(v, scale)]


def sandwich(n, ring_c, ring_h, height, twist, metal):
    """Two rings of CH about a metal atom, one turned by twist degrees."""
    return [(metal, 0, 0, 0)] + [
        a for tag, r in (("C", ring_c), ("H", ring_h))
        for a in ring(tag, n, r, height) + ring(tag, n, r, -height, twist)]


def moved(atoms, index, shift):
    out = list(atoms)
    tag, *xyz = out[index]
    out[index] = (tag,) + tuple(c + d for c, d in zip(xyz, shift))
    return out


C60 = shell("C", (0, 1, 3 * PHI), .7) + shell("C", (1, 2 + PHI, 2 * PHI), .7) + \
    shell("C", (PHI, 2, 2 * PHI + 1), .7)
B12H12 = shell("B", (0, 1, PHI), 1.69 / (1 + PHI * PHI) ** .5) + \
    shell("H", (0, 1, PHI), 2.89 / (1 + PHI * PHI) ** .5)
# The dodecahedron has the vertices (1, 1, 1) and (0, 1/PHI, PHI) with cyclic
# permutations; its edge is 2/PHI.
S20 = .77 * PHI
C20H20 = [("C",) + p for p in
          sorted({tuple(round(S20 * c, 9) for c in q) for q in
                  signed((1, 1, 1)) + [q for w in cyclic(0, 1 / PHI, PHI) for q in signed(w)]})]
C20H20 += [("H",) + tuple(c * (1 + 1.09 / math.hypot(*a[1:])) for c in a[1:])
           for a in list(C20H20)]


def rotations():
    """The 60 rotations of an icosahedron with vertices at (0, 1, PHI)."""
    def about(axis, degrees):
        r = math.hypot(*axis)
        x, y, z = (v / r for v in axis)
        c, s = math.cos(math.radians(degrees)), math.sin(math.radians(degrees))
        t = 1 - c
        return ((c + x * x * t, x * y * t - z * s, x * z * t + y * s),
                (y * x * t + z * s, c + y * y * t, y * z * t - x * s),
                (z * x * t - y * s, z * y * t + x * s, c + z * z * t))
    gens = about((0, 1, PHI), 72), about((1, 1, 1), 120)
    ops = [((1, 0, 0), (0, 1, 0), (0, 0, 1))]
    for o in ops:
        for g in gens:
            q = tuple(tuple(sum(g[i][k] * o[k][j] for k in range(3)) for j in range(3))
                      for i in range(3))
            if all(max(abs(q[i][j] - r[i][j]) for i in range(3) for j in range(3)) > 1e-6
                   for r in ops):
                ops.append(q)
    return ops


# One atom 0.6 A off every mirror plane, turned by the 60 rotations.
CHIRAL60 = [("He",) + tuple(sum(row[k] * (3.3, 1.7, 3.5)[k] for k in range(3)) for row in o)
            for o in rotations()]
C7H7 = ring("C", 7, 1.612) + ring("H", 7, 2.70)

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
    ("C60", "IH", C60),
    ("B12H12 2-", "IH", B12H12),
    ("dodecahedrane", "IH", C20H20),
    ("cycloheptatrienyl cation", "D7H", C7H7),
    ("two C7H7 rings, eclipsed", "D7H", sandwich(7, 1.612, 2.70, 1.7, 0, "Fe")),
    ("two C7H7 rings, staggered", "D7D", sandwich(7, 1.612, 2.70, 1.7, 360 / 14, "Fe")),
    ("C7H7 and a cap atom", "C7V", C7H7 + [("Fe", 0, 0, 1.8)]),
    ("uranocene", "D8H", sandwich(8, 1.842, 2.93, 1.93, 0, "U")),
    ("uranocene, staggered", "D8D", sandwich(8, 1.842, 2.93, 1.93, 22.5, "U")),
    # Moved by less than the tolerance.
    ("C60, one atom 0.004 off", "IH", moved(C60, 5, (.002, .003, -.002))),
    ("uranocene, twisted by 10 degrees", "D8", sandwich(8, 1.842, 2.93, 1.93, 10, "U")),
    ("C8H8 ring and a cap atom", "C8V", 
     ring("C", 8, 1.842, 1.93) + ring("H", 8, 2.93, 1.93) + [("U", 0, 0, 0)]),
    ("two C7H7 rings, twisted by 10 degrees", "D7", sandwich(7, 1.612, 2.70, 1.7, 10, "Fe")),
    ("two C9H9 rings, eclipsed", "D9H", sandwich(9, 2.05, 3.13, 1.7, 0, "U")),
    ("two C9H9 rings, staggered", "D9D", sandwich(9, 2.05, 3.13, 1.7, 20, "U")),
    ("ring C10H10", "D10H", ring("C", 10, 2.26) + ring("H", 10, 3.35)),
    ("two C10H10 rings, staggered", "D10D", sandwich(10, 2.26, 3.35, 1.7, 18, "U")),
    ("two C10H10 rings, twisted by 7 degrees", "D10", sandwich(10, 2.26, 3.35, 1.7, 7, "U")),
    ("C10H10 and a cap atom", "C10V", ring("C", 10, 2.26) + ring("H", 10, 3.35) + [("U", 0, 0, 1.8)]),
    ("C10O10 ring, O turned by 7.3 degrees", "C10H", ring("C", 10, 2.26) + ring("O", 10, 3.35, 0, 7.3)),
    ("two C5O5 rings, turned O", "S10", ring("C", 5, 1.2, 1.7) + ring("O", 5, 2.3, 1.7, 9.7) +
     ring("C", 5, 1.2, -1.7, 36) + ring("O", 5, 2.3, -1.7, 45.7)),
    ("C7O7 ring, O turned by 7.3 degrees", "C7H", ring("C", 7, 1.612) + ring("O", 7, 2.7, 0, 7.3)),
    # Chiral: the 60 rotations alone.
    ("He60, 60 atoms in a chiral shell", "I", CHIRAL60),
    ("C20He60, dodecahedron in a chiral shell", "I",
     [("C", x, z, y) for _, x, y, z in C20H20[:20]] + CHIRAL60),
    ("uranocene, one atom 0.004 off", "D8H",
     moved(sandwich(8, 1.842, 2.93, 1.93, 0, "U"), 3, (.002, .003, -.002))),
    # Only the lower symmetry.
    ("C60, one atom 0.1 off", "C1", moved(C60, 5, (.07, .05, -.04))),
    ("B12H12 2-, one atom 0.1 off", "C1", moved(B12H12, 3, (.07, .05, -.04))),
    ("cycloheptatrienyl, one atom 0.1 off", "C1", moved(C7H7, 2, (.07, .05, -.04))),
    ("uranocene, one atom 0.1 off", "C1", moved(sandwich(8, 1.842, 2.93, 1.93, 0, "U"), 3, (.07, .05, -.04))),
    ("(CH3)3CCl, methyls turned by 10 degrees", "C3", butyl_chloride(10)),
    ("NH3, one bond 0.1 longer", "CS",
     [("N", 0, 0, 0), ("H", 1.033, 0, .417)] + ring("H", 3, .94, .38)[1:]),
    ("ferrocene, one C as N", "CS", [("N",) + a[1:] if i == 1 else a
                                     for i, a in enumerate(ferrocene(36))]),
]


def generated(group):
    """The operations of a group the tables lack, from generators written here.

    Twofold axes lie at k*pi/n from x (from y for odd n in Dn and Dnh, as the
    table of D5 has them); the planes of Cnv at k*pi/n from x, those of Dnd
    between the axes."""
    kind, n, suffix = group[0], int(group[1:].rstrip("HVD")), group[-1] if group[-1] in "HVD" else ""
    odd = n % 2 == 1
    mul = lambda a, b: [[sum(a[i][k] * b[k][j] for k in range(3)) for j in range(3)]
                        for i in range(3)]
    rot = lambda a: [[math.cos(a), -math.sin(a), 0], [math.sin(a), math.cos(a), 0], [0, 0, 1]]
    mirror = lambda a: [[math.cos(2 * a), math.sin(2 * a), 0],
                        [math.sin(2 * a), -math.cos(2 * a), 0], [0, 0, 1]]
    twofold = lambda a: mul(mirror(a), [[1, 0, 0], [0, 1, 0], [0, 0, -1]])
    flip = [[1, 0, 0], [0, 1, 0], [0, 0, -1]]
    gens = [mul(rot(2 * math.pi / n), flip) if kind == "S" else rot(2 * math.pi / n)]
    if kind == "D":
        gens.append(twofold(math.pi / 2 if odd and suffix != "D" else 0.0))
    if suffix == "H":
        gens.append(flip)
    if suffix == "V":
        gens.append(mirror(0.0))
    if suffix == "D":
        gens.append(mirror(math.pi / (2 * n)))
    ops = [[[1, 0, 0], [0, 1, 0], [0, 0, 1]]]
    for o in ops:
        for g in gens:
            q = mul(g, o)
            if not any(max(abs(q[i][j] - r[i][j]) for i in range(3) for j in range(3)) < 1e-9
                       for r in ops):
                ops.append(q)
    return [[r + [0.0] for r in o] for o in ops]


# The number of symmetry-unique atoms, for the chain Clean, getfrag, genmol.
UNIQUE = {"C60": 1, "B12H12 2-": 2, "dodecahedrane": 2, "cycloheptatrienyl cation": 2,
          "He60, 60 atoms in a chiral shell": 1, "C20He60, dodecahedron in a chiral shell": 2,
          "ring C10H10": 2, "two C10H10 rings, staggered": 3, "two C5O5 rings, turned O": 2,
          "two C7H7 rings, staggered": 3, "uranocene": 3, "benzene": 2}


def regenerated(impl, atoms, group, xyz, unique):
    """Clean, the unique atoms, and the molecule made from them; "" or a fault."""
    group = group.capitalize()  # D7h, as ECCE writes it
    now = [[t, z, p] for (t, z, _), p in zip(atoms, xyz)]
    rc, out = C.run(C.program(impl, "cleansym_cpp"), C.deck(now, THRESHOLD, group, tags=False))
    if rc:
        return "Clean, status %d" % rc
    now = [[t, z, p] for (t, z, _), p in zip(now, S.parse_output("cleansym", out)["xyz"])]
    rc, out = C.run(C.program(impl, "getfrag_cpp"), C.deck(now, THRESHOLD, group))
    kept = [now[i - 1] for i in S.parse_output("getfrag", out)["idx"]] if rc == 0 else []
    if len(kept) != unique:
        return "%d unique atoms" % len(kept)
    rc, out = C.run(C.program(impl, "genmol_cpp"), C.deck(kept, THRESHOLD, group))
    full = S.parse_output("genmol", out)["atoms"] if rc == 0 else []
    if len(full) != len(now) or any(
            min(math.dist(p, q) for u, q in full if u == t) > 1e-3 for t, _, p in now):
        return "generated molecule differs, %d atoms" % len(full)
    return ""


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--impl", required=True)
    ap.add_argument("--turns", type=int, default=40, help="orientations per molecule")
    a = ap.parse_args()

    rng, failed = random.Random(1478), 0
    for name, group, kinds in MOLECULES:
        atoms = [[tag, CHARGE[tag], list(xyz)] for tag, *xyz in kinds]
        ops, wrong = (generated(group) if group[1:2] in ("1", "7", "8", "9") and group != "C1" and group != "D8H"
                      else C.operations(a.impl, "symops_cpp", group)), {}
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
            elif name in UNIQUE:
                why = regenerated(a.impl, atoms, group, found["xyz"], UNIQUE[name])
            if why:
                wrong[why] = wrong.get(why, 0) + 1
        failed += bool(wrong)
        print("%s %s, %d atoms, %s %s" % ("FAIL" if wrong else "ok  ", name, len(atoms),
                                          group, wrong or ""))
    print("%d failed" % failed)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
