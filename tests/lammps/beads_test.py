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
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from systems import ARGON, PARSERS, Checker, deck, fcc, param, run, thermo    # noqa: E402
import results_test                                # noqa: E402

check = Checker()
MD = 'Molecular Dynamics'
ONE = [('C', [0.0, 0.0, 0.0])]          # a structure ECCE needs and the melt does not use


def preprocess(folder, text):
    """What lammps.launchpp leaves for Launch, or None."""
    folder.mkdir(exist_ok=True)
    (folder / 'lammps.lmpin').write_text(text)
    (folder / 'postParams').write_text('inputFile: lammps.lmpin\nnumProcs: 1\n')
    subprocess.run([sys.executable, str(PARSERS / 'lammps.launchpp'), '-p', 'postParams'], cwd=str(folder), check=True)
    path = folder / 'ecce-structure.mvm'
    return path.read_text() if path.exists() else None


def beadDeck(folder, structure, generator, template, theory):
    """(deck, None) or (None, message) of a generator given a structure of beads."""
    folder.mkdir()
    (folder / 'b.frag').write_text(structure)
    # The options the editor gives a code with a basis set.
    files = ['-p', '-f'] if template else ['-p', '-f', '-b']
    (folder / 'b.basis').write_text('\n')
    (folder / 'b.param').write_text(param(MD, theory=theory))
    names = [template] if template else sorted(p.name for p in PARSERS.glob('*.tpl'))[:1]
    shutil.copy(str(PARSERS / names[0]), str(folder / 'b.tpl'))
    done = subprocess.run([sys.executable, str(PARSERS / generator)] + files + ['-n', 'b', '-t', 'b.tpl'],
                          cwd=str(folder), stdout=subprocess.PIPE, stderr=subprocess.PIPE, universal_newlines=True)
    if done.returncode:
        return None, done.stderr
    return (folder / 'b.tpl').read_text(), done.stderr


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
        text0 = text
        for name, (runtype, settings, words) in {
                'a minimisation': ('Geometry', {}, 'Molecular Dynamics only'),
                'one bead per chain': (MD, dict(ChainLength=1), 'at least 2 beads'),
                'too few beads': (MD, dict(Chains=1, ChainLength=5), '5 beads are too few'),
                'no density': (MD, dict(BeadDensity=0), 'the bead density must be')}.items():
            text, err = deck(top / name, ONE, None, runtype, theory='KremerGrest', **settings)
            check(text is None and words in err, 'refused: ' + name, err or text)
        made = preprocess(top / 'small', text0)
        check(made is not None and 'length_unit: sigma\n' in made and 'num_atoms: 80\n' in made and
              'num_bonds: 72\n' in made and made.endswith('bead_list:\n' + '1\n' * 80),
              'the launch gets the chains as a structure', (made or '')[:300])
        argon, _ = deck(top / 'argon', *fcc(['Ar'], 5.3, 2), MD, LJParameters=ARGON, Cutoff=5.0, Ensemble='NVT')
        check(argon is not None and preprocess(top / 'argon', argon) is None, 'a deck of atoms makes no structure')
        for theory in ('LJ', 'ClayFF'):
            given, err = beadDeck(top / ('beads-' + theory), made, 'ai.lammps', 'lammps.tpl', theory)
            check(given is None and 'made of beads' in err, 'refused: beads with ' + theory, err or given)
        given, err = beadDeck(top / 'beads-kg', made, 'ai.lammps', 'lammps.tpl', 'KremerGrest')
        check(given is not None, 'the melt again, from a copy that holds beads', err)
        for path in sorted(PARSERS.glob('ai.*')):
            # GROMACS runs prepared files and reads no structure here.
            if path.name in ('ai.lammps', 'ai.gromacs'):
                continue
            given, err = beadDeck(top / ('x' + path.name), made, path.name, None, 'DFT')
            check(given is None and 'made of beads' in err, 'refused: beads given to ' + path.name, err or given)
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
        check(set(found) - set(per) == {'VERSION', 'ETIME', 'BEADTRACE', 'LATTICEVEC'}, 'nothing is stored under a key with a '
              'physical unit, and no frame of beads as atoms', sorted(found))
        frames = found['BEADTRACE']
        check(len(frames) == 21 and all(unit == 'sigma' and len(v) == 3 * chains * length for _, v, unit in frames),
              'the frames are stored in sigma', [(len(v), unit) for _, v, unit in frames[:2]])
        cells = found['LATTICEVEC']
        dump = (folder / 'lammps.lammpstrj').read_text().split('ITEM: BOX BOUNDS')[1].splitlines()[1].split()
        edge = float(dump[1]) - float(dump[0])
        check(len(cells) == len(frames) and all(unit == 'sigma' and len(v) == 9 and v[0] > 0 and v[1] == v[2] == v[3] == 0
                                                for _, v, unit in cells) and abs(cells[0][1][0] - edge) < 1e-4,
              'each frame has its box in sigma, as the beads are: %.3f' % edge, [(v[0], u) for _, v, u in cells[:2]])
        structure = preprocess(folder, text)
        rows = structure.split('atom_list:\n')[1].splitlines()
        pairs = structure.split('bond_list:\n')[1].split('\nbead_types')[0].splitlines()
        check(len(pairs) == chains * (length - 1), 'the structure has every bond', len(pairs))
        xyz = frames[-1][1]
        far = max(math.dist(xyz[3 * i:3 * i + 3], xyz[3 * j:3 * j + 3])
                  for i, j in ((int(p.split()[0]) - 1, int(p.split()[1]) - 1) for p in pairs))
        check(far < 1.5 and len(rows) > chains * length, 'and they hold in the last frame: %.2f at most' % far)
        results_test.progress(folder, ['md point=20000/20000'], 'done=yes')
    finally:
        shutil.rmtree(str(top), ignore_errors=True)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
