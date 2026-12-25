#!/usr/bin/env python3
"""Elastic constants (#1484): the analysis with matrices of known answer, the
input and its refusals, and with lmp copper and silicon at 0 K against the
published numbers of the two potentials."""
import json
import math
import random
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from metals_test import choice, crystal                      # noqa: E402
from reaxff_test import job                                  # noqa: E402
from systems import PARSERS, Checker, deck                   # noqa: E402
sys.path.insert(0, str(PARSERS))
import md_elastic                                            # noqa: E402

check = Checker()
MD, MIN = 'Molecular Dynamics', 'Geometry'


def cubic(a, b, c):
    return [[(a if i == j else b) if i < 3 and j < 3 else c if i == j else 0.0 for j in range(6)] for i in range(6)]


def made_up(c, e, noise=0.0, rows=1, rest=0.0, volume=2.0):
    """Rows of a crystal of matrix C (GPa) under a pressure REST (GPa)."""
    out, random_ = [], random.Random(3)
    states = [(0, [0.0] * 6)] + [(2 * d + 1 + k, [s * e if i == d else 0.0 for i in range(6)]) for d in range(6) for k, s in enumerate((1, -1))]
    for state, strain in states:
        stress = [sum(c[i][j] * strain[j] for j in range(6)) for i in range(6)]
        energy = volume / md_elastic.ENERGY * sum(s * x for s, x in zip(stress, strain)) / 2
        for _ in range(rows):
            out.append([state, volume, energy] + [1e4 * (-s + (rest if i < 3 else 0) + random_.gauss(0, noise)) for i, s in enumerate(stress)])
    return out


def analysis():
    near = lambda a, b, t=1e-6: abs(a - b) < t
    r = md_elastic.analyse(made_up(cubic(170, 120, 75), 1e-3), 1e-3, False)
    check(all(near(r.matrix[i][j], cubic(170, 120, 75)[i][j]) for i in range(6) for j in range(6)) and not r.warnings, 'a cubic crystal gives its matrix back', r.warnings)
    # Closed forms for a cubic crystal: G_V = (C11-C12+3C44)/5, G_R = 5(C11-C12)C44/(4C44+3(C11-C12)).
    check(near(r.moduli[0][2], 410 / 3) and near(r.moduli[1][0], 55) and near(r.moduli[1][1], 5 * 50 * 75 / 450) and near(r.anisotropy, 3), 'its bulk and shear modulus and anisotropy', r.moduli)
    check(all(near(a, b) for a, b in zip(r.energy, (170, 170, 170, 75, 75, 75))), 'the energies give the diagonal too', r.energy)
    low = [[0.0] * 6 for _ in range(6)]
    for i in range(6):
        for j in range(6):
            low[i][j] = (100 + 10 * i if i == j else 3 + min(i, j) + 2 * max(i, j))
    r = md_elastic.analyse(made_up(low, 1e-3), 1e-3, False)
    check(r.cubic is None and near(r.matrix[1][4], low[1][4]), 'a triclinic one, 21 different constants, is not called cubic')
    check(any('not stable' in w for w in md_elastic.analyse(made_up(cubic(100, 120, 75), 1e-3), 1e-3, False).warnings), 'C11 < C12 is called unstable')
    check(near(md_elastic.lowest(cubic(100, 120, 75)), -20), 'with its eigenvalue C11-C12')
    check(any('not at rest' in w for w in md_elastic.analyse(made_up(cubic(170, 120, 75), 1e-3, rest=2), 1e-3, False).warnings), 'a cell under pressure is named')
    r = md_elastic.analyse(made_up(cubic(170, 120, 75), 1e-2, noise=0.1, rows=250), 1e-2, True)
    # 200 rows kept, both ways: 0.1 / sqrt(200) / (0.01 sqrt 2) = 0.5 GPa.
    diagonal = sum(r.error[i][i] for i in range(6)) / 6
    check(0.25 < diagonal < 0.8 and abs(r.cubic[0][0] - 170) < 4 * r.cubic[0][1], 'noise of known size gives its error, %.2f GPa for 0.5' % diagonal, r.cubic)
    check(r.moduli_error and 0 < r.moduli_error[1][2] < 2, 'and one for the moduli', r.moduli_error)
    try:
        md_elastic.analyse(made_up(cubic(170, 120, 75), 1e-3)[:9], 1e-3, False)
        check(False, 'a run that stopped early is refused')
    except ValueError as exc:
        check('8 of the 12' in str(exc), 'a run that stopped early is refused', exc)


def decks(top):
    atoms, cell = crystal(['Cu'], 'fcc', 3.615, 2)
    n = 0
    def ask(runtype, **settings):
        nonlocal n
        n += 1
        return deck(top / ('d%d' % n), atoms, cell, runtype, theory='EAM', Potential=choice('Cu_mishin1.eam.alloy'), Elastic=1, **settings)
    text, err = ask(MIN)
    check(text and text.count('change_box all x final') == 12 and text.count('\nminimize ') == 14 and
          text.index('change_box all triclinic') < text.index('dump trajectory') < text.index('undump'), 'minimisation: 13 more, outside the trajectory', err)
    text, err = ask(MD, Ensemble='NVT', Steps=39000, StageEquilibrate=1, EquilibrationEnsemble='NPT', EquilibrationSteps=1000)
    runs = [int(line.split()[1]) for line in (text or '').splitlines() if line.startswith('run ')]
    check(runs == [1000] + [1000 + 3000 * k for k in range(1, 14)], 'dynamics: the 13 cells share the steps', err or runs)
    count = next(line[6:] for line in (PARSERS / 'lammps.desc').read_text().splitlines() if line.startswith('Begin=^run') and '(\\d+)' in line)
    ends = [int(m) for m in re.findall(count, text or '', re.M)]
    check(ends == [1000] + [40000] * 13, 'Progress counts to the end of the last cell', ends)
    for more in ({}, dict(ContinueFrom='x')):
        text, err = ask(MD, Ensemble='NVT', Steps=39950, ThermoEvery=100, **more)
        runs = [line.split() for line in (text or '').splitlines() if line.startswith('run ')]
        total = sum(int(r[1]) for r in runs) if more else int(runs[-1][1])
        check(len(runs) == 13 and total == 39950, 'every step asked for is run' + (', continued' if more else ''), err or runs)
    for settings, word in ((dict(Ensemble='NPT', Steps=39000), 'NVT'), (dict(Ensemble='NVT', Steps=5000), 'at least 16900'),
                           (dict(Ensemble='NVT', Steps=39000, Stretch=1), 'stretching'), (dict(Ensemble='NVT', Steps=39000, ElasticStrainHot=9), 'at most 5'),
                           (dict(Ensemble='NVT', Steps=39000, TemperatureRamp=1, FinalTemperature=500), 'ramp')):
        text, err = ask(MD, **settings)
        check(text is None and word in err, 'refused: ' + word, err)


# Mishin 2001, PRB 63, 224106 (169.9, 122.6, 76.2) and the NIST Interatomic Potentials
# Repository's own calculation for both files (Cu 169.881, 122.604; Si, Tersoff 1988 PRB 37, 6991).
PUBLISHED = (('EAM', 'Cu_mishin1.eam.alloy', 'Cu', 'fcc', 3.64, 3, (169.9, 122.6, 76.2)),
             ('Tersoff', 'Si.tersoff', 'Si', 'dia', 5.46, 2, (121.705, 85.809, 10.310)))


def runs(top):
    for theory, name, element, lattice, a, size, want in PUBLISHED:
        atoms, cell = crystal([element], lattice, a, size)
        text, err = deck(top / element, atoms, cell, MIN, theory=theory, Potential=choice(name), RelaxCell=1, Elastic=1)
        folder = top / (element + 'run')
        rc, log = job(folder, text or '')
        kept = next(iter(folder.rglob('ecce-parse-elastic.txt')), None)
        if not check(rc == 0 and kept, element + ' runs and its rows are kept', err or log[-800:]):
            continue
        said = subprocess.run([sys.executable, str(PARSERS / 'lammps_elastic.py'), str(kept)], capture_output=True, text=True)
        got = json.loads(said.stdout)
        values = [v for v, _ in got['cubic'] or []]
        check(len(values) == 3 and all(abs(g - w) < 0.1 for g, w in zip(values, want)) and not got['warnings'],
              '%s: C11 C12 C44 %s GPa, published %s' % (name, ' '.join('%.2f' % v for v in values), want), said.stderr or got['warnings'])
        check(all(abs(e - got['matrix'][k][k]) < 0.1 for k, e in enumerate(got['energy'])), 'the energies agree', got['energy'])
        shown = subprocess.run([sys.executable, str(PARSERS / 'lammps.elastic')], input=kept.read_text(), capture_output=True, text=True).stdout
        check(shown.count('key: ') == 6 and 'MDELC44' in shown, 'MD Summary gets six values', shown)


with tempfile.TemporaryDirectory() as tmp:
    analysis()
    decks(Path(tmp))
    if shutil.which('lmp'):
        runs(Path(tmp))
    else:
        print('SKIP the runs: no lmp')
sys.exit(check.finish())
