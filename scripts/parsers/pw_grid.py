# The k-point grid ECCE recommends for a cell, shared by the plane-wave codes.
#
# The rule (help/src/qe-choosing-settings.md says the same): along each axis the
# grid number times the distance between the lattice planes (the cell length, in a
# rectangular cell) is at least 20 angstrom for an insulator and 36 for a metal.
# That is a spacing of 2 pi / 20 = 0.31 and 0.17 per angstrom.  Silicon in its
# cube of 8 atoms, 4 x 4 x 4, is then 0.2 mRy per atom from the converged energy; a
# metal, with its Fermi surface, needs more: aluminium gets 16 x 16 x 16, a start
# value that is to be checked.  An axis with empty
# space (a molecule in a box, a slab) gets one point.
#
# The grid is never shifted, so it always holds the Gamma point, whether the
# numbers are odd or even: a shifted grid breaks the symmetry of a hexagonal cell.

import math

from pw_lattice import det

INSULATOR = 20.0
METAL = 36.0
# Layers of a crystal are closer than this (angstrom); qe_check.py uses the same.
EMPTY = 4.5


def _cross(a, b):
    return [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]


def axes(cell, atoms):
    """For each cell axis: distance between its lattice planes, and the widest layer
    without atoms (angstrom).  ATOMS are Cartesian positions."""
    volume = det(cell)
    if abs(volume) < 1e-3:
        raise ValueError('the lattice vectors do not span a cell')
    out = []
    for i in range(3):
        normal = _cross(cell[(i + 1) % 3], cell[(i + 2) % 3])
        height = abs(volume) / math.sqrt(sum(x * x for x in normal))
        t = sorted(sum(p[k] * normal[k] for k in range(3)) / volume % 1.0 for p in atoms)
        gap = max(y - x for x, y in zip(t, t[1:] + [t[0] + 1.0])) if t else 0.0
        out.append((height, gap * height))
    return out


def recommend(cell, atoms, metal):
    """(three grid numbers, the reason in a few words)"""
    reach = METAL if metal else INSULATOR
    grid, empty = [], []
    for name, (height, gap) in zip('abc', axes(cell, atoms)):
        if gap > EMPTY:
            empty.append(name)
            grid.append(1)
        else:
            # Rounded first: 20 / 4.99999 is four points, not five.
            grid.append(max(1, math.ceil(round(reach / height, 2))))
    if len(empty) == 3:
        return grid, 'a molecule in a box: Gamma point only'
    why = '%s: points at most %s per Å apart' % (('metal', '0.13') if metal else ('insulator', '0.32'))
    if empty:
        why += '; empty space along ' + ' and '.join(empty)
    return grid, why


def hints(grid, why):
    return [('kpoints', 'Recommended: %d x %d x %d' % tuple(grid)), ('kpoints-why', why)]
