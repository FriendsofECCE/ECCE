"""Small structures and the generator call the LAMMPS tests share."""
import math
import os
import re
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
PARSERS = Path(os.environ.get('ECCE_TEST_PARSERS_DIR') or REPO / 'scripts/parsers')
THEORY = ('Units', 'LJParameters', 'Cutoff', 'Mixing', 'TailCorrection', 'Charges', 'ClayffBend', 'MinffAngle',
          'KspaceAccuracy', 'Potential', 'PotentialFile', 'MeamParameterFile', 'SnapCore', 'Chains', 'ChainLength', 'BeadDensity',
          'PreparedSystem', 'Constraints', 'PreparedCutoffs', 'SystemSource', 'BoxKind1', 'BoxKind2', 'BoxN1', 'BoxN2',
          'BoxDensity', 'BoxAtom1', 'BoxAtom2', 'BoxMolecule1', 'BoxMolecule2', 'BoxForceField', 'BoxWater', 'MineralWater', 'MineralAngle',
          'MineralIons', 'MineralSalt', 'MineralCation', 'MineralAnion', 'MineralIonDistance')
ARGON = 'Ar 0.238 3.405'
FCC = ((0, 0, 0), (.5, .5, 0), (.5, 0, .5), (0, .5, .5))


def fcc(symbols, a, n):
    """n x n x n cubic cells; symbols are taken in turn for the four sites."""
    atoms = [(symbols[s % len(symbols)], [(c + d) * a for c, d in zip((i, j, k), site)])
             for i in range(n) for j in range(n) for k in range(n) for s, site in enumerate(FCC)]
    return atoms, [[a * n, 0, 0], [0, a * n, 0], [0, 0, a * n]]


def readPdb(path):
    """(atoms, cell) of one of the shipped mineral cells."""
    atoms, cell = [], None
    for line in Path(path).read_text().splitlines():
        if line.startswith('CRYST1'):
            a, b, c = [float(line[6 + 9 * i:15 + 9 * i]) for i in range(3)]
            al, be, ga = [math.radians(float(line[33 + 7 * i:40 + 7 * i])) for i in range(3)]
            x, y = c * math.cos(be), c * (math.cos(al) - math.cos(be) * math.cos(ga)) / math.sin(ga)
            cell = [[a, 0, 0], [b * math.cos(ga), b * math.sin(ga), 0], [x, y, math.sqrt(c * c - x * x - y * y)]]
        elif line.startswith('ATOM'):
            atoms.append((line[76:78].strip().capitalize(), [float(line[30 + 8 * i:38 + 8 * i]) for i in range(3)]))
    return atoms, cell


def repeat(atoms, cell, n):
    out = []
    for i in range(n[0]):
        for j in range(n[1]):
            for k in range(n[2]):
                shift = [i * cell[0][x] + j * cell[1][x] + k * cell[2][x] for x in range(3)]
                out += [(s, [r[x] + shift[x] for x in range(3)]) for s, r in atoms]
    return out, [[x * m for x in v] for v, m in zip(cell, n)]


def frag(atoms, cell=None):
    text = 'title:\ttest\ntype:\tmolecule\n'
    if cell:
        text += 'lattice_vectors: \n' + ''.join('%.10f %.10f %.10f\n' % tuple(v) for v in cell)
    text += 'num_atoms: %d\natom_info: symbol cart\natom_list:\n' % len(atoms)
    return text + ''.join('%s %.10f %.10f %.10f\n' % ((s,) + tuple(r)) for s, r in atoms)


def param(runtype, **settings):
    if 'LJParameters' in settings:
        settings.setdefault('Charges', 'none')
    text = 'title: test\nCategory: FF\nTheory: %s\nRunType: %s\nCharge: 0\n' % (settings.pop('theory', 'LJ'), runtype)
    for key, value in settings.items():
        group = 'Theory' if key in THEORY else 'Runtype'
        text += 'ES.%s.LAMMPS.%s: %s\n' % (group, key, value)
    return text


def deck(folder, atoms, cell, runtype, con=None, **settings):
    """(deck text or None, stderr) of ai.lammps in a fresh folder; con is the
    constraint file's text."""
    folder = Path(folder)
    folder.mkdir(parents=True)
    (folder / 'x.frag').write_text(frag(atoms, cell))
    (folder / 'x.param').write_text(param(runtype, **settings))
    if con:
        (folder / 'x.con').write_text(con)
    (folder / 'lammps.lmpin').write_bytes((PARSERS / 'lammps.tpl').read_bytes())
    proc = subprocess.run([sys.executable, str(PARSERS / 'ai.lammps'), '-p', '-f', '-n', 'x', '-t', 'lammps.lmpin'] + (['-c'] if con else []),
                          cwd=str(folder), stdout=subprocess.PIPE, stderr=subprocess.PIPE, universal_newlines=True)
    if proc.returncode:
        return None, proc.stderr
    return (folder / 'lammps.lmpin').read_text(), proc.stderr


def dataSection(text):
    return text.split('# ecce-data begin\n', 1)[1].rsplit('# ecce-data end', 1)[0]


def run(lmp, folder, text):
    """Run a deck as the job script does (one process); the log's text."""
    folder = Path(folder)
    (folder / 'lammps.data').write_text(dataSection(text))
    for name, content in re.findall(r'(?s)# ecce-file begin (\S+)\n(.*?)# ecce-file end', text):
        (folder / name).write_text(content)
    env = dict(os.environ, OMP_NUM_THREADS='1')
    proc = subprocess.run([lmp, '-in', 'lammps.lmpin', '-log', 'lammps.lmpout', '-screen', 'none'],
                          cwd=str(folder), env=env, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, universal_newlines=True, timeout=600)
    log = (folder / 'lammps.lmpout').read_text() if (folder / 'lammps.lmpout').exists() else ''
    return proc.returncode, log, proc.stdout


def thermo(log):
    """The rows LAMMPS prints between the header line and "Loop time"."""
    rows, names = [], None
    for line in log.splitlines():
        words = line.split()
        if words[:1] == ['Step']:
            names = words
        elif line.startswith('Loop time'):
            names = None
        elif names and len(words) == len(names):
            try:
                rows.append(dict(zip(names, map(float, words))))
            except ValueError:
                pass
    return rows


class Checker:
    def __init__(self):
        self.failed = 0

    def __call__(self, ok, what, detail=''):
        print('%s  %s' % ('ok  ' if ok else 'FAIL', what))
        if not ok:
            self.failed += 1
            print('      ' + str(detail).strip().replace('\n', '\n      ')[-1500:])
        return ok

    def finish(self):
        print('%d failed' % self.failed if self.failed else 'all passed')
        return 1 if self.failed else 0
