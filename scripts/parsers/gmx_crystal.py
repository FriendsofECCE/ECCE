#!/usr/bin/env python3
"""GROMACS Prepare, source "Box of molecules": the crystals gmx_box.py starts
from.  Positions and lengths in nm, cells orthogonal, standard library only.

    ice(cells, density)     ice Ih with disordered protons
    salt(cells, a, gap)     the rock-salt lattice of two ions
"""

import math
import random

# Ice Ih in an orthogonal cell a, a√3, c of 8 molecules, with the ideal
# c/a = √(8/3): fractions of the cell.  No layer of molecules lies on z = 0, so
# a vacuum there cuts only the bonds along c.
OXYGENS = ((0, 1 / 3, 5 / 16), (1 / 2, 5 / 6, 5 / 16), (0, 1 / 3, 11 / 16), (1 / 2, 5 / 6, 11 / 16),
           (1 / 2, 1 / 6, 3 / 16), (0, 2 / 3, 3 / 16), (1 / 2, 1 / 6, 13 / 16), (0, 2 / 3, 13 / 16))
CELL_VOLUME = math.sqrt(3) * math.sqrt(8 / 3)        # in units of a cubed
OO = math.sqrt(3 / 8)                                # in units of a


def _ice_bonds(cells):
    """Every hydrogen bond once: (molecule, molecule, cells crossed, vector / a)."""
    size = (1, math.sqrt(3), math.sqrt(8 / 3))
    near = []
    for i, p in enumerate(OXYGENS):
        for j, q in enumerate(OXYGENS):
            for shift in ((x, y, z) for x in (-1, 0, 1) for y in (-1, 0, 1) for z in (-1, 0, 1)):
                d = [(q[k] + shift[k] - p[k]) * size[k] for k in range(3)]
                if abs(math.sqrt(sum(v * v for v in d)) - OO) < 0.01 and (i < j):
                    near.append((i, j, shift, d))
    nx, ny, nz = cells
    bonds = []
    for x in range(nx):
        for y in range(ny):
            for z in range(nz):
                for i, j, shift, d in near:
                    to = (x + shift[0], y + shift[1], z + shift[2])
                    wrap = tuple(t // n for t, n in zip(to, cells))
                    t = [t % n for t, n in zip(to, cells)]
                    bonds.append((((x * ny + y) * nz + z) * 8 + i, ((t[0] * ny + t[1]) * nz + t[2]) * 8 + j, wrap, d))
    return bonds


def _loops(bonds, molecules, rng):
    """The bonds taken apart into closed loops at random.  A loop that points one
    way round gives each of its molecules one bond out and one in: with two
    loops through every molecule the ice rules hold whichever way each points."""
    free = [[] for _ in range(molecules)]
    for b, (i, j, _, _) in enumerate(bonds):
        free[i].append(b)
        free[j].append(b)
    used = [False] * len(bonds)
    loops = []
    for start in range(molecules):
        while True:
            free[start] = [b for b in free[start] if not used[b]]
            if not free[start]:
                break
            nodes, steps, place = [start], [], {start: 0}
            while True:
                here = nodes[-1]
                b = rng.choice([b for b in free[here] if not used[b]])
                used[b] = True
                forward = bonds[b][0] == here
                there = bonds[b][1] if forward else bonds[b][0]
                steps.append((b, forward))
                if there not in place:
                    place[there] = len(nodes)
                    nodes.append(there)
                    continue
                at = place[there]
                loops.append(steps[at:])
                for node in nodes[at + 1:]:
                    del place[node]
                del nodes[at + 1:], steps[at:]
                if not steps:
                    break
    return loops


def ice(cells, density, mass, seed=1):
    """(box, [(oxygen, bond out, bond out), ...], net dipole in molecular dipoles).

    A loop adds to the dipole only by the times it crosses the cell, so the
    directions of the crossing loops are chosen for a sum of zero."""
    a = (8 * mass / 602.214076 / density / CELL_VOLUME) ** (1 / 3)
    unit = (a, a * math.sqrt(3), a * math.sqrt(8 / 3))
    box = [n * u for n, u in zip(cells, unit)]
    molecules = 8 * cells[0] * cells[1] * cells[2]
    bonds = _ice_bonds(cells)
    rng = random.Random(seed)
    best = None
    for _ in range(20):
        loops = _loops(bonds, molecules, rng)
        cross = []
        for loop in loops:
            w = [0, 0, 0]
            for b, forward in loop:
                for k in range(3):
                    w[k] += bonds[b][2][k] if forward else -bonds[b][2][k]
            cross.append([v * edge for v, edge in zip(w, box)])
        some = [n for n, w in enumerate(cross) if any(w)]
        for _ in range(20):
            sign = [rng.choice((1, -1)) for _ in loops]
            total = [sum(sign[n] * cross[n][k] for n in some) for k in range(3)]
            moved = True
            while moved:
                moved = False
                rng.shuffle(some)
                for n in some:
                    new = [t - 2 * sign[n] * v for t, v in zip(total, cross[n])]
                    if sum(v * v for v in new) < sum(v * v for v in total) - 1e-9:
                        total, sign[n], moved = new, -sign[n], True
            size = math.sqrt(sum(v * v for v in total))
            if best is None or size < best[0] - 1e-9:
                best = (size, loops, sign)
            if size < 1e-6:
                break
        if best[0] < 1e-6:
            break
    size, loops, sign = best
    out = [[] for _ in range(molecules)]
    for loop, s in zip(loops, sign):
        for b, forward in loop:
            i, j, _, d = bonds[b]
            if forward == (s > 0):
                out[i].append(d)
            else:
                out[j].append([-v for v in d])
    waters = []
    for n in range(molecules):
        rest, i = divmod(n, 8)
        rest, z = divmod(rest, cells[2])
        x, y = divmod(rest, cells[1])
        waters.append(([(c + f) * u for c, f, u in zip((x, y, z), OXYGENS[i], unit)], out[n][0], out[n][1]))
    # the two bonds out of a molecule add up to 2/√3 of an O-O distance
    return box, waters, size / (2 / math.sqrt(3) * OO * a)


def place_water(oxygen, first, second, atoms):
    """The atoms (name, x, y, z) of a water in its own frame, its hydrogens
    turned towards the bonds first and second."""
    def unit(v):
        size = math.sqrt(sum(c * c for c in v))
        return [c / size for c in v]
    v = unit([p - q for p, q in zip(first, second)])
    u = unit([p + q for p, q in zip(first, second)])
    w = [v[1] * u[2] - v[2] * u[1], v[2] * u[0] - v[0] * u[2], v[0] * u[1] - v[1] * u[0]]
    return [(name, *(oxygen[k] + x * v[k] + y * u[k] + z * w[k] for k in range(3))) for name, x, y, z in atoms]


def salt(cells, a, gap):
    """(box, positions of the first ion, of the second), gap nm free on every side."""
    ions = ([], [])
    for i in range(2 * cells[0]):
        for j in range(2 * cells[1]):
            for k in range(2 * cells[2]):
                ions[(i + j + k) % 2].append([gap + (n + 0.5) * a / 2 for n in (i, j, k)])
    return [n * a + 2 * gap for n in cells], ions[0], ions[1]
