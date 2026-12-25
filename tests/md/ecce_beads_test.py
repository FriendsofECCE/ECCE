#!/usr/bin/env python3
"""ECCE-MD's beads as ECCE runs them (#1519).

    tests/md/ecce_beads_test.py [--program ecce-md]

The input of both models, what is refused, the structure made at launch, and
the readers: the rows and the frames keep reduced units under keys of their own.
"""
import argparse
import math
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import ecce_input_test as inputs                    # noqa: E402
from ecce_input_test import PARSERS, WATER, Checker, verify    # noqa: E402
from ecce_results_test import geomtrace             # noqa: E402

check = Checker()
inputs.check = check
KEYS = ('Chains', 'ChainLength', 'BeadDensity', 'Lipids', 'LipidBoxEdge', 'LipidBoxHeight', 'LipidStart')
ROW = ('       400       2.0000       1.1000     -400.000000       50.000000     -350.000000      '
       '580.000000         0.000000         5.4533     4049.665142      3248.979544')


def deck(folder, theory, runtype='Molecular Dynamics', **settings):
    folder.mkdir(parents=True)
    text = 'title: test\nCategory: FF\nTheory: %s\nRunType: %s\nCharge: 0\n' % (theory, runtype)
    for key, value in settings.items():
        text += 'ES.%s.ECCEMD.%s: %s\n' % ('Theory' if key in KEYS else 'Runtype', key, value)
    (folder / 'x.param').write_text(text)
    (folder / 'x.frag').write_text(inputs.frag(WATER, None))
    (folder / 'eccemd.mdin').write_bytes((PARSERS / 'eccemd.tpl').read_bytes())
    done = subprocess.run([sys.executable, str(PARSERS / 'ai.eccemd'), '-p', '-f', '-n', 'x', '-t', 'eccemd.mdin'],
                          cwd=str(folder), stdout=subprocess.PIPE, stderr=subprocess.PIPE, universal_newlines=True)
    return (None if done.returncode else (folder / 'eccemd.mdin').read_text()), done.stderr


def made(folder):
    (folder / 'launch.param').write_text('inputFile: eccemd.mdin\n')
    subprocess.run([sys.executable, str(PARSERS / 'eccemd.launchpp'), '-p', 'launch.param'], cwd=str(folder), check=True)
    return (folder / 'ecce-structure.mvm').read_text()


def thermo(row):
    out = subprocess.run([sys.executable, str(PARSERS / 'eccemd.thermo')], input=row + '\n', stdout=subprocess.PIPE,
                         universal_newlines=True, check=True).stdout
    return {k: float(v) for k, v in re.findall(r'key: (\S+)\nsize:\n1\nvalues:\n(\S+)', out)}, out


def patterns():
    """(keys or curve, pattern) of each entry of eccemd.desc."""
    for part in (PARSERS / 'eccemd.desc').read_text().split('[END]'):
        begin = re.search(r'^Begin=(.*)$', part, re.M)
        yield part, begin.group(1) if begin else '$^'


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--program')
    program = parser.parse_args().program
    program = program and shutil.which(program)
    work = Path(tempfile.mkdtemp(prefix='eccemd-beads-'))
    try:
        cases = {'melt': ('KremerGrest', dict(Chains=20, ChainLength=10), 20, 10),
                 'random': ('CookeLipid', dict(Lipids=80, LipidBoxEdge=8, LipidBoxHeight=12), 80, 3),
                 'bilayer': ('CookeLipid', dict(Lipids=163, LipidStart='ready bilayer'), 163, 3)}
        for name, (theory, settings, count, length) in cases.items():
            text, err = deck(work / name, theory, Steps=1000, FrameEvery=200, **settings)
            check(text is not None, name + ': the input is written', err)
            if text is None:
                continue
            check(text.index('\nmodel ') < text.index('\nruntype md'), name + ': the model sets the units first')
            check('steps 800\n' in text and 'equilibration_steps 200\n' in text, name + ': the first fifth is not averaged')
            code, said = verify(work / name, text)
            check(code == 0, name + ': the Input Checker accepts it', said)
            mvm = made(work / name)
            check('length_unit: sigma\n' in mvm and 'num_atoms: %d\n' % (count * length) in mvm and
                  'num_bonds: %d\n' % (count * (length - 1)) in mvm, name + ': the beads and bonds of the structure')
            kinds = mvm.split('bead_list:\n')[1].split()
            check(kinds == (['1', '2', '2'] * count if length == 3 else ['1'] * count * length), name + ': types of the beads')
            if program:
                done = subprocess.run([program, 'eccemd.mdin'], cwd=str(work / name), stdout=subprocess.PIPE,
                                      stderr=subprocess.STDOUT, universal_newlines=True)
                check(done.returncode == 0, name + ': ecce-md runs it', done.stdout[-400:])
                rows = [r for r in done.stdout.splitlines() if re.match(r'\s*\d+\s+\d+\.\d{4}\s', r)]
                check(len(rows) > 5 and all(r.split()[-1] == str(count * length) for r in rows), name + ': rows end with the beads')
                frames, err = geomtrace(text + '\nECCE-TRAJ\n' + (work / name / 'eccemd.gro').read_text())
                trace, cells = frames.get('BEADTRACE', []), frames.get('LATTICEVEC', [])
                check(len(trace) == 6 and len(cells) == 6 and 'GEOMTRACE' not in frames, name + ': frames of beads', err)
                bonds = [math.dist(f[i], f[i + 1]) for f, _ in trace for i in range(count * length - 1) if (i + 1) % length]
                check(bool(bonds) and 0.8 < min(bonds) and max(bonds) < 1.5, name + ': chains are whole, in sigma')
                box = float(mvm.split('lattice_vectors:\n')[1].split()[0])
                check(bool(cells) and abs(cells[0][0][0][0] - box) < 1e-3, name + ': the box of the structure and the frames')
        for what, theory, settings in (('lipids too close', 'CookeLipid', dict(LipidStart='ready bilayer', LipidBoxEdge=7)),
                                       ('box too small', 'KremerGrest', dict(Chains=1, ChainLength=10)),
                                       ('no minimisation', 'KremerGrest', dict(runtype='Geometry'))):
            text, err = deck(work / what, theory, **settings)
            check(text is None and err.strip(), what + ' is refused', err)
        values, out = thermo(ROW + '      200')
        check(values == dict(LJTEVEC=-1.75, LJPEVEC=-2.0, LJTEMPVEC=1.1, LJPRESSVEC=5.4533) and 'units' not in out,
              'a row of beads: energies per bead, no physical unit', out)
        check('TEMPVEC' in thermo(ROW)[0] and 'LJTEVEC' not in thermo(ROW)[0], 'a row of atoms is read as before')
        for part, begin in patterns():
            hit, atoms = bool(re.search(begin, ROW + '      200')), bool(re.search(begin, ROW))
            if '[LJTEVEC]' in part:
                check(hit and not atoms, 'eccemd.desc: rows of beads go to the reduced keys')
            elif '[TEMPVEC]' in part or 'Progress=gmx-' in part and atoms:
                check(atoms and not hit, 'eccemd.desc: %s takes no beads' % begin[:30])
    finally:
        shutil.rmtree(str(work))
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
