#!/usr/bin/env python3
"""Density of states of a pw.x run on a dense grid (#153): qe.bands on made-up
levels, whose density of states is known, in the frame of a stored pw.x output;
and silicon of pw.x 6.7 against dos.x (width 0.2 eV).
"""
import itertools
import math
import re
import sys
import tempfile
from pathlib import Path

import qe_bands_test as base
from qe_bands_test import QE, check, failures, numbers, properties

FRAME = (QE / 'si_bands.pwout').read_text()
FRAME = FRAME[FRAME.index('ECCE band structure:'):].split('\n', 1)[1]
CELL = [[float(v) for v in row] for row in re.findall(r'a\([123]\) = \( +(\S+) +(\S+) +(\S+) \)', FRAME)[:3]]


def output(n, width, points, levels, rotations=None, metal=False):
    """The frame with these k-points (k, weight), levels and, if given, rotations."""
    head = FRAME[:FRAME.index('     number of k points=')]
    if rotations is not None:
        first = re.search(r'^ +cryst\. +s\( 1\)', head, re.M).start()
        text = ''.join(' cryst.   s(%2d) = (%6d     %6d     %6d      )\n' % ((i + 1,) + tuple(r[0])) +
                       ''.join('                  (%6d     %6d     %6d      )\n' % tuple(row) for row in r[1:]) + '\n'
                       for i, r in enumerate(rotations))
        head = head[:first] + text
    listed = ''.join('        k(%5d) = (%12.7f%12.7f%12.7f), wk =%12.7f\n' % ((i + 1,) + tuple(k) + (w,))
                     for i, (k, w) in enumerate(points))
    levels = ''.join('\n          k = 0.0000 0.0000 0.0000 (     1 PWs)   bands (ev):\n\n' +
                     ''.join(''.join('%9.4f' % v for v in e[i:i + 8]).join(('  ', '\n')) for i in range(0, len(e), 8))
                     for e in levels)
    return ('ECCE density of states: %d %d %d %g\n' % (*n, width) + head +
            '     number of k points= %5d%s\n                       cart. coord. in units 2pi/alat\n\n' % (
                len(points), '  Fermi-Dirac smearing, width (Ry)=  0.0100' if metal else '') +
            '                       cryst. coord.\n' + listed + '\n     End of band structure calculation\n' + levels +
            '\n     Writing output data file ./si.save/\n')


def grid(n):
    return [tuple(i / m for i, m in zip(p, n)) for p in itertools.product(*map(range, n))]


def reduced(points, alike):
    """One of each set of equivalent k-points; alike(k) is the same for those only."""
    sets = {}
    for k in points:
        sets.setdefault(alike(k), []).append(k)
    return [(s[0], 2 * len(s) / len(points)) for s in sets.values()]


def columns(found):
    flat = numbers(found, 'DOS')
    return flat[0::3], flat[1::3], flat[2::3]


def near(column, energies, e):
    return column[min(range(len(energies)), key=lambda i: abs(energies[i] - e))]


def main():
    with tempfile.TemporaryDirectory() as name:
        where = Path(name) / 'dos.pwout'

        def dos(*args, **kw):
            where.write_text(output(*args, **kw))
            return properties(where)

        # Simple cubic s band, -2 (cos + cos + cos): 0.142747 states per spin at its middle
        # (Van Hove), and a flat empty band above.
        turn = [[[s[i] if j == p[i] else 0 for j in range(3)] for i in range(3)]
                for p in itertools.permutations(range(3)) for s in itertools.product((1, -1), repeat=3)]
        band = lambda k: [-2 * sum(math.cos(2 * math.pi * x) for x in k), 9.0]
        n = (16, 16, 16)
        few = reduced(grid(n), lambda k: tuple(sorted(min(x, 1 - x) for x in k)))
        found = dos(n, 0, few, [band(k) for k, _ in few], turn, metal=True)
        e, d, below = columns(found)
        check(len(few) == 165 and abs(near(d, e, 0) / 2 - 0.142747) < 3e-3, 'tetrahedra: middle of a cubic s band', near(d, e, 0) / 2)
        check(abs(near(below, e, 0) - 1) < 2e-3 and abs(near(below, e, 7) - 2) < 1e-5, 'tetrahedra: half and all of the states')
        check(abs(sum(d) * 0.05 - below[-1]) < 0.06 * max(d), 'the curve adds up to the states below')
        check('VALENCETOP' not in found, 'a metal has no edges')
        every = [(k, 2.0 / 4096) for k in grid(n)]
        full = columns(dos(n, 0, every, [band(k) for k, _ in every], [[[1, 0, 0], [0, 1, 0], [0, 0, 1]]], metal=True))
        check(max(abs(a - b) for a, b in zip(d + below, full[1] + full[2])) < 2e-5, 'the same with and without symmetry')

        # The operations pw.x printed for silicon, with levels made of three shells of lattice
        # vectors, which tell all inequivalent points apart.
        n = (8, 8, 8)
        shells = {}
        for m in itertools.product(range(-3, 4), repeat=3):
            r2 = round(sum(sum(m[i] * CELL[i][j] for i in range(3)) ** 2 for j in range(3)), 4)
            shells.setdefault(r2, []).append(m)
        shells = [shells[r] for r in sorted(shells)[1:4]]
        waves = lambda k: tuple(round(sum(math.cos(2 * math.pi * sum(a * b for a, b in zip(k, m))) for m in s), 6) + 0.0 for s in shells)
        few = reduced(grid(n), waves)
        level = lambda k: [i * 4.0 - 0.1 * w for i, w in enumerate(waves(k) + (0, 0, 0))]
        found = dos(n, 0, few, [level(k) for k, _ in few])
        check(len(few) == 29 and 'DOS' in found, 'fcc: 29 k-points fill the 8 x 8 x 8 grid with the operations printed', len(few))
        top, bottom = max(level(k)[3] for k, _ in few), min(level(k)[4] for k, _ in few)
        check(found.get('VALENCETOP') and abs(numbers(found, 'VALENCETOP')[0] - top) < 1e-4 and
              abs(numbers(found, 'CONDUCTIONBOTTOM')[0] - bottom) < 1e-4, 'fcc: edges of eight electrons')
        e, d, below = columns(found)
        check(abs(near(below, e, 0.5 * (top + bottom)) - 8) < 1e-5, 'eight states below the gap')

        # Gaussian: one level is one bell curve.
        one = [(k, w) for k, w in few]
        e, d, below = columns(dos(n, 0.2, one, [[1.0, 5.0]] * len(one)))
        check(abs(near(d, e, 1.0) - 2 * math.erf(0.025 / 0.2) / 0.05) < 1e-4 and abs(near(below, e, 1.0) - 1) < 1e-4 and
              abs(near(below, e, 3.0) - 2) < 1e-5, 'Gaussian: mean height over a step, half and all of a level', near(d, e, 1.0))

        found = dos(n, 0, few[:-1], [level(k) for k, _ in few[:-1]])
        check('DOS' not in found, 'k-points that do not fill the grid give no curve')

        # dos.x sums over whole steps: its states are those half a step further up.
        found = properties(QE / 'si_dos.pwout')
        e, d, below = columns(found)
        rows = [[float(v) for v in l.split()] for l in (QE / 'si_dos_gauss.dos').read_text().splitlines()[1:]]
        def of(x, column):
            j = max(1, min(range(len(rows)), key=lambda i: abs(rows[i][0] - x)))
            j += rows[j][0] < x and j + 1 < len(rows)
            (x0, *a), (x1, *b) = rows[j - 1], rows[j]
            return a[column] + (b[column] - a[column]) * (x - x0) / (x1 - x0)
        inside = [i for i, x in enumerate(e) if rows[1][0] < x < rows[-1][0] - 0.05]
        worst = max(abs(d[i] - of(e[i], 0)) for i in inside), max(abs(below[i] - of(e[i] - 0.025, 1)) for i in inside)
        check(len(inside) > 250 and worst[0] < 0.013 and worst[1] < 0.005, 'silicon: the curve of dos.x', worst)
        check(numbers(found, 'VALENCETOP') == [6.2501] and numbers(found, 'CONDUCTIONBOTTOM') == [6.8506] and
              len(numbers(found, 'KPOINTS')) == 8 * 4, 'silicon: edges on the grid, k-points of the SCF')
        where.write_text((QE / 'si_dos.pwout').read_text().replace('8 8 8 0.2', '8 8 8 0'))
        e, d, below = columns(properties(where))
        check(abs(near(below, e, 6.55) - 8) < 1e-5, 'silicon, tetrahedra: eight states below the gap')

        text = (QE / 'si_bands.pwout').read_text()
        where.write_text(text + output(n, 0, few, [level(k) for k, _ in few]))
        found, bands = properties(where), properties(QE / 'si_bands.pwout')
        check('DOS' in found and all(found[k] == bands[k] for k in bands if k not in ('CPUSEC', 'ETIME')),
              'behind a band structure it changes no other result')
    print('FAILED: %s' % '; '.join(failures) if failures else 'PASSED')
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
