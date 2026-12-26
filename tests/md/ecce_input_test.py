#!/usr/bin/env python3
"""ai.eccemd: the inputs it writes, what it refuses, and ecce-md reading them (#1181).

    tests/md/ecce_input_test.py [--update] [--program ecce-md]

Each case's input must equal ecce_golden/<case>.mdin; --update rewrites them
(read the diff). The Input Checker must find nothing wrong with them and find
the damage in broken copies. With --program, ecce-md must accept each one
(runtype energy). The tables of eccemd_molecules.py and the checker's keywords
must be those of src/md/models.cpp and input.cpp.
"""
import argparse
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
PARSERS = REPO / 'scripts/parsers'
sys.dont_write_bytecode = True
sys.path[:0] = [str(HERE.parent / 'lammps'), str(PARSERS)]
from systems import Checker, fcc, frag    # noqa: E402
import eccemd_check                        # noqa: E402
import eccemd_molecules as known           # noqa: E402

check = Checker()
MD, MIN = 'Molecular Dynamics', 'Geometry'
THEORY = ('WaterModel', 'Cutoff', 'TailCorrection', 'Copies', 'Density')
WATER = [('O', [0, 0, 0]), ('H', [0.7572, 0, 0.5865]), ('H', [-0.7572, 0, 0.5865])]
METHANE = [('C', [0, 0, 0])] + [('H', [0.63 * x, 0.63 * y, 0.63 * z]) for x, y, z in
                                ((1, 1, 1), (1, -1, -1), (-1, 1, -1), (-1, -1, 1))]
ETHANE = [('C', [0, 0, 0.765]), ('H', [1.02, 0, 1.16]), ('H', [-0.51, 0.883, 1.16]), ('H', [-0.51, -0.883, 1.16]),
          ('C', [0, 0, -0.765]), ('H', [-1.02, 0, -1.16]), ('H', [0.51, 0.883, -1.16]), ('H', [0.51, -0.883, -1.16])]
PROPANE = [('C', [1.27, 0, -0.26]), ('C', [0, 0, 0.585]), ('C', [-1.27, 0, -0.26]),
           ('H', [0, 0.88, 1.24]), ('H', [0, -0.88, 1.24]), ('H', [2.17, 0, 0.36]), ('H', [1.31, 0.88, -0.90]),
           ('H', [1.31, -0.88, -0.90]), ('H', [-2.17, 0, 0.36]), ('H', [-1.31, 0.88, -0.90]), ('H', [-1.31, -0.88, -0.90])]
# Hydrogens first: the sites must not follow the order of the atoms.
METHANOL = [('H', [0.32, 0.89, 0]), ('H', [-1.79, 1.03, 0]), ('H', [-1.79, -0.51, 0.89]), ('H', [-1.79, -0.51, -0.89]),
            ('O', [0, 0, 0]), ('C', [-1.42, 0, 0])]
ETHANOL = METHANOL[4:] + [('C', [-2.0, 1.4, 0])] + [('H', [0.32, 0.89, 0]), ('H', [-1.75, -0.55, 0.88]),
                                                  ('H', [-1.75, -0.55, -0.88]), ('H', [-3.09, 1.35, 0]),
                                                  ('H', [-1.68, 1.95, 0.89]), ('H', [-1.68, 1.95, -0.89])]
CUBE = [[20.0, 0, 0], [0, 20.0, 0], [0, 0, 20.0]]


def moved(atoms, x, y, z, edge=None):
    out = [(s, [r[0] + x, r[1] + y, r[2] + z]) for s, r in atoms]
    return [(s, [c % edge for c in r]) for s, r in out] if edge else out


def lattice(atoms, spacing, n):
    """n^3 copies in a cube, folded into it: those at the faces are cut."""
    edge = spacing * n
    return ([a for i in range(n) for j in range(n) for k in range(n)
             for a in moved(atoms, i * spacing, j * spacing, k * spacing, edge)],
            [[edge, 0, 0], [0, edge, 0], [0, 0, edge]])


def salt(n):
    """n^3 rock salt cells, a = 5.64 Angstrom."""
    a, half = 5.64, 2.82
    return ([('Na' if (i + j + k) % 2 == 0 else 'Cl', [i * half, j * half, k * half])
             for i in range(2 * n) for j in range(2 * n) for k in range(2 * n)],
            [[a * n, 0, 0], [0, a * n, 0], [0, 0, a * n]])


CASES = {
    'argon-fill': (([('Ar', [0, 0, 0])], None), MD, dict(Copies=108, Density=1.4, Temperature=90, Cutoff=8)),
    'argon-crystal-nve': (fcc(['Ar'], 5.4, 3), MD, dict(Ensemble='NVE', Temperature=60, Steps=1000, Cutoff=8)),
    'water-fill-npt': ((WATER, None), MD, dict(Ensemble='NPT', Pressure=100, Copies=216)),
    'water-box': (lattice(WATER, 3.11, 6), MD, dict(WaterModel='TIP3P (rigid)', ThermoEvery=50, FrameEvery=200)),
    'water-flexible': ((WATER, None), MD, dict(WaterModel='SPC/Fw (flexible)', TimeStep=0.5, Copies=216)),
    'nacl-crystal': (salt(4), MD, dict(Temperature=300, TimeStep=1)),
    'nacl-minimise': (salt(4), MIN, dict(ForceTolerance=1, TailCorrection=0)),
    'salt-water-fill': ((sum((moved(WATER, 4 * i, 0, 0) for i in range(20)), [('Na', [0, 5, 0]), ('Cl', [4, 5, 0])]), None),
                        MD, dict(Copies=12, WaterModel='TIP3P (rigid)')),
    'methane-gas': ((METHANE, None), MD, dict(Copies=200, Density=0.01)),
    'ethane': ((ETHANE, None), MD, dict(Copies=200, Density=0.5, Temperature=180)),
    'propane': ((PROPANE, None), MD, dict(Copies=200, Density=0.6, Temperature=220)),
    'methanol-box': (lattice(METHANOL, 5, 4), MD, {}),
}
REFUSED = [
    ('a molecule without parameters', (ETHANOL, None), MD, {}, 'no parameters for C2H6O; ECCE-MD has them for Ne'),
    ('one stranger in a box of water', (moved(ETHANOL, 9, 9, 9) + WATER, CUBE), MD, {}, 'no parameters for C2H6O'),
    ('an element without parameters', ([('Fe', [0, 0, 0])], None), MD, {}, 'no parameters for Fe'),
    ('chlorine is no chloride', ([('Cl', [0, 0, 0]), ('Cl', [1.99, 0, 0])], None), MD, {}, 'no parameters for Cl2'),
    ('a dummy atom', ([('X', [0, 0, 0])], None), MD, {}, 'no parameters for X'),
    ('ions with flexible water', salt(4), MD, dict(WaterModel='SPC/Fw (flexible)', TimeStep=0.5), 'choose a rigid water model'),
    ('flexible water at 2 fs', (WATER, None), MD, dict(WaterModel='SPC/Fw (flexible)'), 'at most 1 fs'),
    ('a box below twice the cutoff', salt(2), MD, {}, '11.28 Angstrom, is less than twice the cutoff of 9 Angstrom'),
    ('too few copies for the cutoff', (WATER, None), MD, dict(Copies=20), 'use more copies'),
    ('a slanted cell', (salt(4)[0], [[0, 11.28, 11.28], [11.28, 0, 11.28], [11.28, 11.28, 0]]), MD, {}, 'rectangular box'),
    ('one molecule in a cell', (WATER, CUBE), MD, {}, 'the box holds one molecule'),
    ('a water out of shape', (WATER[:2] + [('H', [0.9, 0.3, 0])] + moved(WATER, 5, 5, 5), CUBE), MD, {}, 'too distorted'),
    ('too many sites', (WATER, None), MD, dict(Copies=9000), '27000 interaction sites are too many'),
    ('a density of zero', (WATER, None), MD, dict(Density=0), 'the density must be'),
    ('an unknown ensemble', (WATER, None), MD, dict(Ensemble='NVX'), "'NVX' is not offered"),
    ('a thermostat at 0 K', (WATER, None), MD, dict(Temperature=0), 'the temperature must be'),
    ('steps with a fraction', (WATER, None), MD, dict(Steps='100.5'), "not '100.5'"),
    ('a run type it has not', (WATER, None), 'Vibration', {}, "unsupported runtype 'Vibration'"),
    ('no atoms', ([], None), MD, {}, 'no atoms'),
]


def deck(folder, atoms, cell, runtype, **settings):
    folder.mkdir(parents=True)
    text = 'title: test\nCategory: FF\nTheory: BuiltIn\nRunType: %s\nCharge: 0\n' % runtype
    for key, value in settings.items():
        text += 'ES.%s.ECCEMD.%s: %s\n' % ('Theory' if key in THEORY else 'Runtype', key, value)
    (folder / 'x.param').write_text(text)
    (folder / 'x.frag').write_text(frag(atoms, cell))
    (folder / 'eccemd.mdin').write_bytes((PARSERS / 'eccemd.tpl').read_bytes())
    proc = subprocess.run([sys.executable, str(PARSERS / 'ai.eccemd'), '-p', '-f', '-n', 'x', '-t', 'eccemd.mdin'],
                          cwd=str(folder), stdout=subprocess.PIPE, stderr=subprocess.PIPE, universal_newlines=True)
    # Bytes, so that a line end that is not the same everywhere is a difference.
    return (None if proc.returncode else (folder / 'eccemd.mdin').read_bytes().decode()), proc.stderr


def verify(folder, text):
    path = folder / 'check.mdin'
    path.write_text(text)
    proc = subprocess.run([sys.executable, str(PARSERS / 'verifyinput'), '-f', str(path), '-c', 'ECCE-MD', '-a', '3'],
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
    return proc.returncode, proc.stdout


def tables():
    cpp = (REPO / 'src/md/input.cpp').read_text()
    real = set(re.findall(r'key == "([a-z_]+)"', cpp[cpp.index('if (key == "units")'):cpp.index('unknown keyword')]))
    check(len(real) > 30 and real == eccemd_check.KEYWORDS, 'the checker knows the keywords of input.cpp',
          sorted(real ^ eccemd_check.KEYWORDS))
    types, shapes, names = {}, {}, {}
    source = (REPO / 'src/md/models.cpp').read_text()
    for model, text in re.findall(r'\{"([\w-]+)",.*?R"\((.*?)\)"', source, re.S):
        types[model], block, molecule = {}, '', ''
        for words in (line.split() for line in text.splitlines()):
            if not words or words[0] == 'end':
                block = ''
            elif words[0] in ('types', 'molecule'):
                block, molecule = words[0], words[-1]
            elif block == 'types':
                types[model][words[0]] = (float(words[1]), float(words[2]))
            elif words[0] == 'atom':
                names.setdefault(molecule, {}).setdefault(model, []).append(words[1])
            elif words[0] == 'bond' and words[4] == 'rigid':
                shapes.setdefault((model, molecule), []).append((int(words[1]) - 1, int(words[2]) - 1, float(words[3])))
    # The beads are not made from molecules of atoms; the checker has their types.
    for model, kinds in eccemd_check.BEADS.items():
        check(tuple(types.pop(model, ())) == kinds, 'the beads of ' + model + ' are those of models.cpp')
    names.pop('lipid', None)
    check(types == known.TYPES, 'masses and charges are those of models.cpp', types)
    want = {name: [list(sites)] for name, sites in known.KNOWN.values() if len(sites) > 1}
    check({k: [list(x) for x in {tuple(v) for v in m.values()}] for k, m in names.items()} == want and
          {k: tuple(v) for k, v in eccemd_check.MOLECULES.items()} == {k: tuple(v[0]) for k, v in want.items()},
          'the molecules and their sites are those of models.cpp', names)
    # The third side of a rigid water is an angle there.
    ours = {k: [r for r in v if r[:2] != (1, 2) or k[1] != 'water'] for k, v in known.RIGID.items()}
    check(ours == shapes, 'the rigid bonds are those of models.cpp', shapes)


def accepted(program, folder, text):
    text = re.sub(r'(?m)^runtype .*$', 'runtype energy', text)
    (folder / 'energy.mdin').write_text(text)
    proc = subprocess.run([program, '--threads', '1', 'energy.mdin'], cwd=str(folder), stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, universal_newlines=True, timeout=200)
    return proc.returncode == 0 and 'ecce-md finished normally' in proc.stdout, proc.stdout


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--update', action='store_true')
    ap.add_argument('--program')
    args = ap.parse_args()
    tables()
    top = Path(tempfile.mkdtemp(prefix='eccemd-input-'))
    decks = {}
    try:
        for name, ((atoms, cell), runtype, settings) in CASES.items():
            text, err = deck(top / name, atoms, cell, runtype, **settings)
            golden = HERE / 'ecce_golden' / (name + '.mdin')
            if text is not None and args.update:
                golden.write_text(text)
            want = golden.read_text() if golden.exists() else ''
            check(text is not None and text == want, 'input ' + name, err or text)
            if text is None:
                continue
            decks[name] = text
            rc, out = verify(top / name, text)
            check(rc == 0 and 'BAD' not in out and 'UNSURE' not in out, 'the checker accepts ' + name, out)
            if args.program:
                ok, out = accepted(args.program, top / name, text)
                check(ok, 'ecce-md accepts ' + name, out)
        if not args.program:
            print('skip  ecce-md itself: no --program')
        for what, (atoms, cell), runtype, settings, words in REFUSED:
            text, err = deck(top / re.sub(r'\W', '_', what), atoms, cell, runtype, **settings)
            check(text is None and words in err, 'refused: ' + what, err or text)

        fill, box = decks.get('water-fill-npt', ''), decks.get('nacl-crystal', '')
        for what, bad, words in (
                ('a keyword that is none', fill + 'thermostats nose\n', 'no keyword "thermostats"'),
                ('a model that is none', fill.replace('spce', 'spc9'), 'no model "spc9"'),
                ('no atoms', fill.replace('fill water 216\n', ''), 'There are no atoms'),
                ('a molecule of no model', fill.replace('fill water', 'fill benzene'), 'fill needs a molecule'),
                ('a block without end', box.replace('\nend\n', '\n'), 'has no end line'),
                ('an unknown atom type', box.replace('\nCl ', '\nBr ', 1), 'Atom type "Br"'),
                ('a small box', re.sub('(?m)^box .*', 'box 1.5', box), 'less than twice the cutoff')):
            rc, out = verify(top / 'nacl-crystal', bad)
            check(rc == 1 and words in out, 'the checker finds: ' + what, out)
        rc, out = verify(top / 'nacl-crystal', re.sub(r'\nCl .*', '', box, count=1))
        check('net charge of 1.000 e' in out, 'the checker warns of a net charge', out)
    finally:
        shutil.rmtree(str(top), ignore_errors=True)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
