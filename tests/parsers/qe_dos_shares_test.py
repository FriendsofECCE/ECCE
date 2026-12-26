#!/usr/bin/env python3
"""The divided density of states of qe.bands against the plain sum over every level and
energy (#704).  The program fills the levels once and in any order; here nothing is stored:
N(e) = sum of weight * filled part, 0 below a tetrahedron and a quarter for each corner above.
Levels on the energy grid itself, equal levels and flat tetrahedra are among the made-up data."""
import importlib.machinery
import importlib.util
import math
import random
import sys
from pathlib import Path

PARSER = Path(__file__).resolve().parents[2] / 'scripts' / 'parsers' / 'qe.bands'
sys.path.insert(0, str(PARSER.parent))
sys.dont_write_bytecode = True
loader = importlib.machinery.SourceFileLoader('qe_bands', str(PARSER))
qe = importlib.util.module_from_spec(importlib.util.spec_from_loader('qe_bands', loader))
loader.exec_module(qe)


def plain(energy, bands, weights, electrons, width, found, cut):
    if width > 0:
        total = sum(w for _, w in found)
        return sum(electrons * found[k][1] / total * weights[k][b] * 0.5 * math.erfc((level - energy) / width)
                   for k, levels in enumerate(bands) for b, level in enumerate(levels)
                   if abs(level - energy) < 6 * width or level < energy)
    each, out = electrons / sum(cut.values()), 0.0
    for corners, often in cut.items():
        for b in range(len(bands[0])):
            c, a = zip(*sorted((bands[k][b], weights[k][b]) for k in corners))
            if energy < c[0] + 1e-9:            # a flat one is empty at its own energy
                continue
            if energy >= c[3]:
                out += each * often * sum(a) / 4
            else:
                out += each * often * sum(x * y for x, y in zip(qe.corner_shares(c, energy), a))
    return out


def trial(rng, tetrahedra, two):
    nk, nb = rng.randint(2, 6), rng.randint(1, 4)
    found = [((0.0, 0.0, 0.0), rng.choice((1.0, 2.0, 3.0))) for _ in range(nk)]
    spread = rng.choice((0.03, 0.4, 2.5))

    def level(b):
        e = 1.5 * b + rng.uniform(-spread, spread)
        return round(e / 0.025) * 0.025 if rng.random() < 0.4 else e    # on a half step
    spins = [[sorted(level(b) for b in range(nb)) for _ in range(nk)] for _ in range(1 + two)]
    spins[0][rng.randrange(nk)][-1] += 1.0      # the table ends below the highest levels
    cut = {}
    for _ in range(rng.randint(1, 12)):
        corners = tuple(sorted(rng.randrange(nk) for _ in range(4)))
        cut[corners] = cut.get(corners, 0) + 1
    shares = {name: [[[rng.choice((0.0, rng.random())) for _ in range(nb)] for _ in range(nk)] for _ in spins]
              for name in ('A', 'B')}
    width = 0.0 if tetrahedra else rng.choice((0.02, 0.2))
    tables = {}
    qe.run = lambda lines: (None, None, found, spins, nb)
    qe.grid_stars = lambda *a: [0]
    qe.tetrahedra = lambda *a: cut
    qe.projections = lambda *a: shares
    qe.edges = lambda *a: (None, None)
    qe.table = lambda key, rows, *rest: tables.setdefault(key, rows)
    qe.dos(['ECCE projected density of states: 2 2 2 %r' % width])
    worst, rows = 0.0, 0
    keys = ['DOSELEMENTALPHA', 'DOSELEMENTBETA'] if two else ['DOSELEMENT']
    for s, key in enumerate(keys if tables else ()):
        for row in tables[key]:
            rows += 1
            for value, name in zip(row[1:], shares):
                n = [plain((round(row[0] / qe.STEP) + d) * qe.STEP, spins[s], shares[name][s], 2.0 / len(spins), width, found, cut)
                     for d in (-0.5, 0.5)]
                worst = max(worst, abs(value - (n[1] - n[0]) / qe.STEP))
    if two and tables:
        for a, b, c in zip(tables['DOSELEMENT'], *(tables[k] for k in keys)):
            worst = max(worst, max(abs(x - y - z) for x, y, z in zip(a[1:], b[1:], c[1:])))
    return worst, rows


def main():
    rng, failures = random.Random(704), 0
    for tetrahedra in (True, False):
        worst, rows = 0.0, 0
        for i in range(120):
            w, r = trial(rng, tetrahedra, i % 3 == 0)
            worst, rows = max(worst, w), rows + r
        good = worst < 1e-5 and rows > 5000
        failures += not good
        print('  %s %s: %d rows, largest difference %.1e states/eV'
              % ('ok  ' if good else 'FAIL', 'tetrahedra' if tetrahedra else 'broadened levels', rows, worst))
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
