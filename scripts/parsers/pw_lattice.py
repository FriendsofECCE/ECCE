#!/usr/bin/env python3
"""The usual path through the Brillouin zone of a cell, for ai.eccepw and ai.qe."""
import itertools
import re

FLOAT = r'[-+]?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?'

G = ('G', (0, 0, 0))
# Corners in the reciprocal vectors of the conventional cell.  None: a jump.
PATHS = {
    'face-centred cubic': (('L', (.5, .5, .5)), G, ('X', (0, 1, 0)), ('W', (.5, 1, 0)), ('K', (.75, .75, 0)), G),
    'body-centred cubic': (G, ('H', (0, 1, 0)), ('N', (.5, .5, 0)), G, ('P', (.5, .5, .5)), ('H', (0, 1, 0))),
    'simple cubic': (G, ('X', (0, .5, 0)), ('M', (.5, .5, 0)), G, ('R', (.5, .5, .5)), ('X', (0, .5, 0))),
    'tetragonal': (G, ('X', (0, .5, 0)), ('M', (.5, .5, 0)), G, ('Z', (0, 0, .5)), ('R', (0, .5, .5)),
                   ('A', (.5, .5, .5)), ('Z', (0, 0, .5))),
    'orthorhombic': (G, ('X', (.5, 0, 0)), ('S', (.5, .5, 0)), ('Y', (0, .5, 0)), G, ('Z', (0, 0, .5)),
                     ('U', (.5, 0, .5)), ('R', (.5, .5, .5)), ('T', (0, .5, .5)), ('Z', (0, 0, .5))),
    'hexagonal': (G, ('M', (.5, 0, 0)), ('K', (1 / 3, 1 / 3, 0)), G, ('A', (0, 0, .5)), ('L', (.5, 0, .5)),
                  ('H', (1 / 3, 1 / 3, .5)), ('A', (0, 0, .5))),
}
CUBIC = {1: 'simple cubic', 2: 'body-centred cubic', 4: 'face-centred cubic'}


def dot(a, b):
    return sum(x * y for x, y in zip(a, b))


def det(m):
    (a, b, c), (d, e, f), (g, h, i) = m
    return a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g)


def solve(rows, right):
    """x with rows . x = right"""
    whole, out = det(rows), []
    for k in range(3):
        out.append(det([[right[i] if j == k else rows[i][j] for j in range(3)] for i in range(3)]) / whole)
    return out


def conventional(cell):
    """(name, conventional vectors), or None for a lattice without a path here."""
    volume = abs(det(cell))
    vectors = sorted(([sum(n[i] * cell[i][k] for i in range(3)) for k in range(3)]
                      for n in itertools.product((-2, -1, 0, 1, 2), repeat=3) if any(n)), key=lambda v: dot(v, v))

    def right(a, b):
        return abs(dot(a, b)) < 2e-3 * (dot(a, a) * dot(b, b)) ** .5

    def same(a, b):
        return abs(dot(a, a) - dot(b, b)) < 2e-3 * dot(a, a)

    for a in vectors:
        alike = [v for v in vectors if same(a, v) and right(a, v)]
        for b, c in itertools.combinations(alike, 2):
            if right(b, c):
                ratio = abs(det([a, b, c])) / volume
                if abs(ratio - round(ratio)) < 1e-2 and round(ratio) in CUBIC:
                    # The same corner every time: axes along x, y, z where they can be.
                    axes = [[-x for x in v] if sum(v) < 0 else v for v in (a, b, c)]
                    return CUBIC[round(ratio)], sorted(axes, key=lambda v: [round(-x, 3) for x in v])
    a, b, c = cell
    for a, b, c in ((a, b, c), (b, c, a), (c, a, b)):
        if right(a, c) and right(b, c) and same(a, b):
            cosine = dot(a, b) / dot(a, a)
            if abs(cosine) < 2e-3:
                return 'tetragonal', [a, b, c]
            if abs(abs(cosine) - .5) < 2e-3:
                # M and K are meant for 120 degrees between a and b.
                return 'hexagonal', [a, b if cosine < 0 else [y - x for x, y in zip(a, b)], c]
    a, b, c = cell
    if right(a, b) and right(b, c) and right(a, c):
        return 'orthorhombic', [a, b, c]
    return None


def path(cell):
    """(lattice, [(label, k in the reciprocal vectors of CELL)]), or None."""
    found = conventional(cell)
    if not found:
        return None
    name, conv = found
    out = []
    for label, k in PATHS[name]:
        cart = solve(conv, k)          # conv_i . cart = k_i
        out.append((label, [dot(row, cart) for row in cell]))
    return name, out


def route(cell, typed):
    """(lattice or None, [(label, k)]) of the path in the settings; empty text: the lattice's own."""
    if not typed.strip():
        found = path(cell)
        if not found:
            raise ValueError('no path is known for this lattice: type one under Band Structure in Runtype Details, '
                             'for example  G 0 0 0; X 0.5 0 0')
        return found
    out = []
    for part in filter(str.strip, typed.split(';')):
        words = part.split()
        if len(words) != 4 or not all(re.fullmatch(FLOAT, w) for w in words[1:]):
            raise ValueError("the band path has '%s'; a label and three numbers are needed, as in  X 0.5 0 0.5" %
                             part.strip())
        out.append((words[0], [float(w) for w in words[1:]]))
    if len(out) < 2:
        raise ValueError('the band path needs at least two points, with ; between them')
    return None, out
