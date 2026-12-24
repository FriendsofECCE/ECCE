#!/usr/bin/env python3
"""The structure of a box that ecce-md fills with copies (#1181).

    tests/md/made_structure_test.py [--program ecce-md]

eccemd.launchpp writes it for Launch: every copy, bonded as the molecule is, in
the cell, and in the order of the frames; with the program, those of a real run.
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
import ecce_input_test as inputs                    # noqa: E402
from ecce_input_test import ETHANE, MD, METHANOL, PARSERS, WATER, Checker, deck, moved    # noqa: E402
from ecce_results_test import geomtrace             # noqa: E402

check = Checker()
inputs.check = check
ONE = dict(Copies=216, Steps=100, FrameEvery=50, Cutoff=8)
CASES = {                       # atoms, settings, bonds of one copy
    'argon': ([('Ar', [0, 0, 0])], dict(ONE, Density=1.4, Temperature=90), 0),
    'water': (WATER, ONE, 2),
    'ethane': (ETHANE, dict(ONE, Density=0.5), 7),
    'methanol, hydrogens first': (METHANOL, dict(ONE, Density=0.7), 5),
    'salt water': ([('Na', [6, 0, 0])] + WATER + [('Cl', [0, 6, 0])] + moved(WATER, 0, 0, 6), dict(ONE, Copies=108), 4),
}


def made(folder, text):
    (folder / 'eccemd.mdin').write_text(text)
    (folder / 'postParams').write_text('inputFile: eccemd.mdin\nnumProcs: 1\n')
    path = folder / 'ecce-structure.mvm'
    if path.exists():
        path.unlink()
    subprocess.run([sys.executable, str(PARSERS / 'eccemd.launchpp'), '-p', 'postParams'], cwd=str(folder), check=True)
    if not path.exists():
        return None
    lines = path.read_text().splitlines()

    def rows(title, n):
        at = lines.index(title) + 1
        return [w.split() for w in lines[at:at + n]]
    # An empty list of bonds is not written: a reader refused it, and argon has none.
    bonded = 'bond_list:' in lines
    if bonded and 'num_bonds: 0' in lines:
        return None
    count = {w.split(':')[0]: int(w.split(':')[1]) for w in lines if w.startswith('num_')}
    return ([(w[0], [float(x) for x in w[1:]]) for w in rows('atom_list:', count['num_atoms'])],
            [[float(x) for x in w] for w in rows('lattice_vectors:', 3)],
            [(int(w[0]) - 1, int(w[1]) - 1) for w in (rows('bond_list:', count['num_bonds']) if bonded else [])])


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--program')
    program = ap.parse_args().program
    top = Path(tempfile.mkdtemp(prefix='made-'))
    try:
        for name, (atoms, settings, perCopy) in CASES.items():
            folder = top / name.replace(' ', '-')
            text, err = deck(folder, atoms, None, MD, **settings)
            found = made(folder, text)
            if not check(found, name + ': a structure is made', err):
                continue
            all_, cell, bonds = found
            n = settings['Copies']
            check([s for s, _ in all_] == [s for s, _ in atoms] * n, '%s: %d copies' % (name, n), len(all_))
            box = [10 * float(w) for w in text.split('\nbox ')[1].split()[:3]]
            check(all(abs(cell[i][k] - (box[i] if i == k else 0)) < 1e-6 for i in range(3) for k in range(3)),
                  name + ': the cell is the box', cell)
            size = len(atoms)
            check(len(bonds) == perCopy * n and all(
                abs(math.dist(all_[i][1], all_[j][1]) - math.dist(atoms[i % size][1], atoms[j % size][1])) < 1e-3 and
                i // size == j // size for i, j in bonds), name + ': the bonds of each copy are those of the molecule', len(bonds))
            again, err = deck(top / (folder.name + '-again'), all_, cell, MD, **settings)
            check(again and 'fill' not in again and again.count('# ecce-atom') == len(all_),
                  name + ': an input made from it holds the same atoms once', err)
            check(again and made(folder, again) is None, name + ': and leaves the structure alone')
            if program:
                (folder / 'eccemd.mdin').write_text(text)
                done = subprocess.run([str(Path(program).resolve()), 'eccemd.mdin'], cwd=str(folder), stdout=subprocess.PIPE,
                                      stderr=subprocess.STDOUT, universal_newlines=True)
                frames, err = geomtrace(text + '\nECCE-TRAJ\n' + (folder / 'eccemd.gro').read_text()) \
                    if done.returncode == 0 else ({}, done.stdout[-500:])
                trace = frames.get('GEOMTRACE', [])
                check(trace and all([w.split('-', 1)[1] for w in labels] == [s for s, _ in all_] for _, labels in trace),
                      name + ': the frames of a run have its atoms', err)
                check(trace and all(math.dist(rows[i], rows[j]) < 1.7 for rows, _ in trace for i, j in bonds),
                      name + ': and its bonds', err)
        text, _ = deck(top / 'edited', WATER, None, MD, **ONE)
        check(made(top / 'edited', text.replace('fill water 216', 'fill water 300')) is None,
              'an input filled with something else by hand makes none')
        old = '\n'.join(' '.join(w.split()[:6]) if w.startswith('# ecce-atom') else w for w in text.split('\n'))
        check(made(top / 'edited', old) is None, 'an input without the coordinates of the molecule makes none')
    finally:
        shutil.rmtree(str(top))
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
