#!/usr/bin/env python3
"""The bonds of one frame of a reactive run, and its molecules made whole."""
import math

# Covalent radii in Angstrom (Cordero 2008).
RADII = {
    'H': 0.31, 'He': 0.28, 'Li': 1.28, 'Be': 0.96, 'B': 0.84, 'C': 0.76, 'N': 0.71, 'O': 0.66, 'F': 0.57,
    'Ne': 0.58, 'Na': 1.66, 'Mg': 1.41, 'Al': 1.21, 'Si': 1.11, 'P': 1.07, 'S': 1.05, 'Cl': 1.02, 'Ar': 1.06}
OTHER = 1.4
# Reactive runs are hot, so bonds are stretched.  With this margin the molecules
# are those of the bond orders in nearly every frame of hydrogen burning at 3500 K.
MARGIN = 0.5
# LAMMPS' own bonds are taken up to here; one that is longer crosses the box.
LONGEST = 1.5
NONMETALS = {'H', 'B', 'C', 'N', 'O', 'F', 'Si', 'P', 'S', 'Cl', 'Br', 'I', 'He', 'Ne', 'Ar'}


def capacity(elements):
    """Rows of the table of bonds, the same in every frame: two per atom hold
    four bonds at each, six the twelve neighbours in a metal."""
    return len(elements) * (2 if all(e in NONMETALS for e in elements) else 6)


def radius(element):
    return RADII.get(element, OTHER)


def shortest(a, b, v):
    """The vector from A to the nearest image of B in the cell V (None: no cell)."""
    d = [q - p for p, q in zip(a, b)]
    if v:
        for k in (2, 1, 0):
            n = round(d[k] / v[k][k])
            if n:
                d = [x - n * y for x, y in zip(d, v[k])]
    return d


def length(d):
    return math.sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2])


def near(elements, atoms, v):
    """The pairs closer than the sum of their radii and MARGIN."""
    r = [radius(e) for e in elements]
    reach = 2 * max(r) + MARGIN
    if v:
        # In a tilted cell the planes are closer than the edges are long.
        a, b, c = v[0][0], v[1][1], v[2][2]
        apart = [1 / math.sqrt(1 / a ** 2 + (v[1][0] / (a * b)) ** 2 +
                               ((v[1][0] * v[2][1] - b * v[2][0]) / (a * b * c)) ** 2),
                 1 / math.sqrt(1 / b ** 2 + (v[2][1] / (b * c)) ** 2), c]
        bins = [max(1, int(x / reach)) for x in apart]
    where = {}
    for i, p in enumerate(atoms):
        if v:
            fc = p[2] / v[2][2]
            fb = (p[1] - fc * v[2][1]) / v[1][1]
            f = [(p[0] - fb * v[1][0] - fc * v[2][0]) / v[0][0], fb, fc]
            key = tuple(int((x - math.floor(x)) * n) % n for x, n in zip(f, bins))
        else:
            key = tuple(math.floor(x / reach) for x in p)
        where.setdefault(key, []).append(i)
    pairs = []
    steps = (-1, 0, 1)
    for key, members in where.items():
        around = {tuple((key[k] + s[k]) % bins[k] if v else key[k] + s[k] for k in range(3))
                  for s in ((x, y, z) for x in steps for y in steps for z in steps)}
        others = [j for k in around for j in where.get(k, ())]
        for i in members:
            for j in others:
                if j > i and length(shortest(atoms[i], atoms[j], v)) < r[i] + r[j] + MARGIN:
                    pairs.append((i, j))
    return sorted(pairs)


def molecules(count, pairs):
    """(atoms of each molecule, the first atom leading; partners of each atom)."""
    partners = [[] for _ in range(count)]
    for i, j in pairs:
        partners[i].append(j)
        partners[j].append(i)
    seen, groups = [False] * count, []
    for start in range(count):
        if seen[start]:
            continue
        seen[start], group = True, [start]
        for i in group:
            for j in partners[i]:
                if not seen[j]:
                    seen[j] = True
                    group.append(j)
        groups.append(group)
    return groups, partners


def whole(atoms, v, pairs):
    """(atoms, groups): each molecule in one piece, next to its first atom.  A
    solid that goes on through the faces of the box has no whole: its atoms
    stay single."""
    atoms = [list(a) for a in atoms]
    if not v:
        return atoms, [[i] for i in range(len(atoms))]
    groups, partners = molecules(len(atoms), pairs)
    done = []
    for group in groups:
        placed = {group[0]: atoms[group[0]]}
        for i in group:
            for j in partners[i]:
                if j not in placed:
                    placed[j] = [p + d for p, d in zip(placed[i], shortest(placed[i], atoms[j], v))]
        endless = any(length([q - p - d for p, q, d in zip(placed[i], placed[j], shortest(placed[i], placed[j], v))]) > 0.01
                      for i in group for j in partners[i] if j > i)
        if endless:
            done += [[i] for i in group]
            continue
        for i, p in placed.items():
            atoms[i] = p
        done.append(group)
    return atoms, done


def drawn(elements, atoms, pairs):
    """The pairs that are neighbours as the atoms now lie; a bond through a
    face of the box would be a line across it."""
    return [(i, j) for i, j in pairs if length([q - p for p, q in zip(atoms[i], atoms[j])]) <
            radius(elements[i]) + radius(elements[j]) + LONGEST]
