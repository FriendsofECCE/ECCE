#!/usr/bin/env python3
"""The Kremer-Grest bead-spring melt (#1207).

    tests/lammps/beads_test.py [--update]

The deck against golden/kremer-grest.lmpin, refusals, and with lmp a short melt:
its temperature, bond length, pressure and chain size against the model's known
values, and its properties, which must be the ones without a physical unit.
"""
import argparse
import math
import shutil
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from systems import Checker, deck, run, thermo    # noqa: E402
import results_test                                # noqa: E402

check = Checker()
MD = 'Molecular Dynamics'
ONE = [('C', [0.0, 0.0, 0.0])]          # a structure ECCE needs and the melt does not use


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--update', action='store_true')
    update = ap.parse_args().update
    results_test.check = check
    top = Path(tempfile.mkdtemp(prefix='lammps-beads-'))
    try:
        text, err = deck(top / 'small', ONE, None, MD, theory='KremerGrest', Chains=8, ChainLength=10, Steps=500)
        golden = HERE / 'golden/kremer-grest.lmpin'
        if update and text:
            golden.write_text(text)
        check(text is not None and text == golden.read_text(), 'deck kremer-grest', err or text)
        for name, (runtype, settings, words) in {
                'a minimisation': ('Geometry', {}, 'Molecular Dynamics only'),
                'one bead per chain': (MD, dict(ChainLength=1), 'at least 2 beads'),
                'too few beads': (MD, dict(Chains=1, ChainLength=5), '5 beads are too few'),
                'no density': (MD, dict(BeadDensity=0), 'the bead density must be')}.items():
            text, err = deck(top / name, ONE, None, runtype, theory='KremerGrest', **settings)
            check(text is None and words in err, 'refused: ' + name, err or text)
        lmp = shutil.which('lmp')
        if not lmp:
            print('SKIP: lmp (LAMMPS) is not installed; the deck was checked, no run')
            return check.finish() or 77

        chains, length = 50, 20
        folder = top / 'melt'
        text, _ = deck(folder, ONE, None, MD, theory='KremerGrest', Chains=chains, ChainLength=length, Steps=20000,
                       ThermoEvery=100, FrameEvery=1000)
        rc, log, out = run(lmp, folder, text)
        rows = [r for r in thermo(log) if 'Press' in r]
        if not check(rc == 0 and len(rows) == 201, 'the melt runs 200 tau', log[-1500:] + out):
            return check.finish()
        late = rows[50:]
        temperature, pressure = [sum(r[k] for r in late) / len(late) for k in ('Temp', 'Press')]
        check(abs(temperature - 1) < 0.02, 'temperature %.3f for 1' % temperature)
        # Kremer and Grest at density 0.85, T = 1: b = 0.97 and P about 5.
        check(4.6 < pressure < 5.4, 'pressure %.2f (published: about 5)' % pressure)
        bonds, ends = [], []
        for block in (folder / 'lammps.lammpstrj').read_text().split('ITEM: ATOMS')[6:]:
            xyz = [[float(x) for x in row.split()[3:6]] for row in block.splitlines()[1:chains * length + 1]]
            for c in range(chains):
                chain = xyz[c * length:(c + 1) * length]
                bonds += [math.dist(a, b) for a, b in zip(chain, chain[1:])]
                ends.append(math.dist(chain[0], chain[-1]) ** 2)
        b = math.sqrt(sum(x * x for x in bonds) / len(bonds))
        check(abs(b - 0.97) < 0.01 and max(bonds) < 1.5, 'bond length %.3f (0.97), none beyond the spring\'s 1.5' % b)
        ratio = sum(ends) / len(ends) / (length - 1) / b ** 2
        check(1.3 < ratio < 2.1, 'chain size: <R^2>/(N-1)b^2 = %.2f (1 for a free walk, about 1.9 for long chains)' % ratio)

        shutil.copy(str(folder / 'lammps.lammpstrj'), str(folder / 'ecce-parse-traj.txt'))
        found = results_test.properties(folder, MD)
        per = {k: [v for _, values, _ in found[k] for v in values] for k in found if k.startswith('LJ')}
        check(set(per) == {'LJTEVEC', 'LJPEVEC', 'LJTEMPVEC', 'LJPRESSVEC', 'LJDENSVEC'} and
              results_test.close(per['LJPRESSVEC'], [r['Press'] for r in rows]) and
              results_test.close(per['LJTEVEC'], [r['TotEng'] for r in rows]),
              'the reduced values are stored as they are', {k: v[:2] for k, v in per.items()})
        check(not any(unit for k in per for _, _, unit in found[k]), 'none of them has a unit')
        check(set(found) - set(per) == {'VERSION', 'ETIME'}, 'nothing is stored under a key with a physical unit, '
              'and no frame of beads as atoms', sorted(found))
        results_test.progress(folder, ['md point=20000/20000'], 'done=yes')
    finally:
        shutil.rmtree(str(top), ignore_errors=True)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
