#!/usr/bin/env python3
"""The two ends of a neb.x path: read, checked, and joined the shortest way."""
import itertools
import math
import re

BOHR = 0.529177210903


def read_xyz(path):
    """(rows, cell): element and Angstrom position per atom, and the cell of an
    extended-XYZ comment (Lattice="..."), None without one."""
    with open(path, encoding='utf-8', errors='replace') as f:
        lines = f.read().splitlines()
    try:
        count = int(lines[0])
        rows = [(w[0], tuple(float(v) for v in w[1:4])) for w in (l.split() for l in lines[2:2 + count])]
        if count < 1 or len(rows) != count or any(len(r[1]) != 3 or not all(map(math.isfinite, r[1])) for r in rows):
            raise ValueError
    except (IndexError, ValueError):
        raise ValueError('%s is not a complete XYZ file.' % path) from None
    m = re.search(r'Lattice="([^"]*)"', lines[1])
    if not m:
        return rows, None
    try:
        v = [float(x) for x in m[1].split()]
    except ValueError:
        v = []
    if len(v) != 9:
        raise ValueError('%s: the Lattice entry needs nine numbers.' % path)
    return rows, [v[0:3], v[3:6], v[6:9]]


def fractional(cell, d):
    a, b, c = cell
    cross = lambda p, q: (p[1] * q[2] - p[2] * q[1], p[2] * q[0] - p[0] * q[2], p[0] * q[1] - p[1] * q[0])
    dot = lambda p, q: sum(x * y for x, y in zip(p, q))
    volume = dot(a, cross(b, c))
    return [dot(d, n) / volume for n in (cross(b, c), cross(c, a), cross(a, b))]


def nearest(cell, start, end):
    """(position, moved): the periodic image of end closest to start.  Rounding
    alone misses it in a skew cell, so the neighbours are tried too.  An image
    at equal distance keeps the position as given."""
    d = [e - s for s, e in zip(start, end)]
    base = [round(f) for f in fractional(cell, d)]
    best, shift = math.dist(start, end), (0, 0, 0)
    for step in itertools.product((-1, 0, 1), repeat=3):
        n = [b + s for b, s in zip(base, step)]
        length = math.hypot(*(d[k] - sum(n[i] * cell[i][k] for i in range(3)) for k in range(3)))
        if length < best - 1e-6:
            best, shift = length, n
    return tuple(end[k] - sum(shift[i] * cell[i][k] for i in range(3)) for k in range(3)), any(shift)


def join(cell, atoms, path):
    """The structure in path in the periodic images nearest to atoms, and the
    numbers (from 1) of the atoms that were taken through the boundary."""
    rows, other = read_xyz(path)
    if len(rows) != len(atoms):
        raise ValueError('%s has %d atoms, this structure has %d: both ends of the path need the same atoms in the same order.'
                         % (path, len(rows), len(atoms)))
    element = lambda tag: re.match(r'[A-Za-z]{0,2}', tag)[0].capitalize()
    for i, ((a, _), (b, _)) in enumerate(zip(atoms, rows), 1):
        if element(a) != element(b):
            raise ValueError('atom %d is %s in this structure and %s in %s: both ends of the path need the same atoms in the same order.'
                             % (i, a, b, path))
    if other and max(abs(x - y) for p, q in zip(cell, other) for x, y in zip(p, q)) > 1e-3:
        raise ValueError('the unit cell of %s differs from the cell of this structure: neb.x keeps one cell along the path.' % path)
    out, crossed = [], []
    for i, ((sym, start), (_, end)) in enumerate(zip(atoms, rows), 1):
        position, moved = nearest(cell, start, end)
        out.append((sym, position))
        if moved:
            crossed.append(i)
    return out, crossed
