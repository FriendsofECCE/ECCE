#!/usr/bin/env python3
"""The analyses a LAMMPS run shares with GROMACS: energy terms from the thermo
table, and rms, rmsf, gyrate and hbond through mdanalysis on the dump, on a
stored run of two waters with one hydrogen bond (fixtures/water2).

  shared_analyses_test.py --program mdanalysis
"""
import argparse
import json
import math
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

from systems import PARSERS, REPO, Checker

check = Checker()
FIXTURE = Path(__file__).resolve().parent / 'fixtures' / 'water2'
KCAL, ATM = 4.184, 1.01325
MASS = {'O': 15.9994, 'H': 1.00794}


def tool(program, folder, *args):
    env = dict(os.environ, ECCE_MDANALYSIS=str(program))
    done = subprocess.run([sys.executable, str(REPO / 'scripts/ecce_gmxanalysis.py'), str(folder), *args, '--json'],
                          env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, universal_newlines=True)
    try:
        return json.loads(done.stdout.splitlines()[-1])
    except (ValueError, IndexError):
        return {'error': done.stdout + done.stderr}


def frames():
    """[(element, x, y, z)] per frame of the dump, in nm."""
    out = []
    lines = (FIXTURE / 'lammps.lammpstrj').read_text().splitlines()
    for k, line in enumerate(lines):
        if line.startswith('ITEM: ATOMS'):
            out.append([(w[1], float(w[2]) / 10, float(w[3]) / 10, float(w[4]) / 10)
                        for w in (l.split() for l in lines[k + 1:k + 7])])
    return out


def radius(frame):
    m = [MASS[a[0]] for a in frame]
    centre = [sum(mi * a[c + 1] for mi, a in zip(m, frame)) / sum(m) for c in range(3)]
    return math.sqrt(sum(mi * sum((a[c + 1] - centre[c]) ** 2 for c in range(3)) for mi, a in zip(m, frame)) / sum(m))


def near(a, b, tol):
    return a is not None and abs(a - b) <= tol


def test_description():
    plain = subprocess.run([sys.executable, str(PARSERS / 'lammps_mdsystem.py'), str(FIXTURE / 'lammps.lmpin')],
                           stdout=subprocess.PIPE, universal_newlines=True).stdout
    bonded = subprocess.run([sys.executable, str(PARSERS / 'lammps_mdsystem.py'), str(FIXTURE / 'lammps.lmpin'), '--bonds'],
                            stdout=subprocess.PIPE, universal_newlines=True).stdout
    check('bond ' not in plain, 'description: no bond lines unless asked (mdanalysis refuses them)', plain)
    check([l for l in bonded.splitlines() if l.startswith('bond ')] == ['bond 1 2', 'bond 1 3', 'bond 4 5', 'bond 4 6'],
          'description: --bonds gives the bonds of the data file', bonded)


def test_energy(program, folder):
    listed = tool(program, folder, 'energy')
    check(listed.get('terms') == ['Temperature', 'Potential', 'Kinetic', 'Total', 'Pressure', 'Volume', 'Density'],
          'energy: the terms of the thermo table, named as ECCE-MD names them', listed)
    res = tool(program, folder, 'energy', '--terms', 'Potential,pressure,Volume,Density')
    if not check('error' not in res, 'energy: ran', res.get('error')):
        return
    check(res['x']['values'] == [0, 0.05, 0.1, 0.15, 0.2] and res['x']['unit'] == 'ps',
          'energy: one row per time, fs to ps, the minimisation and the repeated stage row left out', res['x'])
    pot, press, vol, dens = res['series']
    check(all(near(v, r * KCAL, 1e-9) for v, r in zip(pot['values'], (-20, -20.5, -21, -20, -19))) and 'kJ' in pot['unit'],
          'energy: kcal/mol to kJ/mol', pot)
    check(near(press['values'][0], 100 * ATM, 1e-9) and press['unit'] == 'bar', 'energy: atm to bar', press)
    check(near(vol['values'][0], 8.0, 1e-9) and near(dens['values'][0], 4.5, 1e-9), 'energy: A^3 to nm^3, g/cm^3 to kg/m^3',
          (vol, dens))
    check(near(res.get('averages_from'), 0.1, 1e-9) and near(res['summary'][0]['average'], -20 * KCAL, 1e-9),
          'energy: averaged over production, from 0.1 ps', (res.get('averages_from'), res['summary'][0]))
    whole = tool(program, folder, 'energy', '--terms', 'Potential', '--begin', '0')
    check(near(whole.get('summary', [{}])[0].get('average'), -20.1 * KCAL, 1e-9), 'energy: --begin 0 averages the whole run',
          whole.get('summary', whole))


def test_trajectory(program, folder):
    shots = frames()
    res = tool(program, folder, 'gyrate', '--group', 'all')
    if check('error' not in res, 'gyrate: ran', res.get('error')):
        check(res['x']['values'] == [0.1, 0.2], 'gyrate: production only (from 0.1 ps)', res['x'])
        rg = res['series'][0]['values']
        check(all(near(v, radius(f), 1e-5) for v, f in zip(rg, shots[1:])) and res['series'][0]['unit'] == 'nm',
              'gyrate: the mass-weighted Rg in nm', (rg, [radius(f) for f in shots[1:]]))

    res = tool(program, folder, 'rms', '--group', 'all', '--begin', '0')
    if check('error' not in res, 'rms: ran', res.get('error')):
        v = res['series'][0]['values']
        check(len(v) == 3 and v[0] < 1e-5 and v[1] < 1e-5 and 0.003 < v[2] < 0.00501,
              'rms: zero for a moved pair, about 0.005 nm when they part by 0.01 nm', v)
    check('GROMACS' in tool(program, folder, 'rms', '--group', 'all', '--against', 'calc',
                            '--refcalc', str(folder)).get('error', ''), 'rms: --against calc is refused with a reason')

    res = tool(program, folder, 'rmsf', '--group', 'all', '--begin', '0')
    if check('error' not in res, 'rmsf: ran', res.get('error')):
        v = res['series'][0]['values']
        check(len(v) == 6 and all(0.0005 < x < 0.004 for x in v), 'rmsf: six small values in nm', v)

    res = tool(program, folder, 'hbond', '--ref', 'all', '--begin', '0')
    if check('error' not in res, 'hbond: ran', res.get('error')):
        check(res['series'][0]['values'] == [1, 1, 1], 'hbond: the one bond in every frame (distances in nm)', res['series'])
        rows = res['table']['rows']
        check(len(rows) == 1 and rows[0][6:9] == [1, 2, 4] and near(rows[0][3], 100, 1e-9),
              'hbond: O1-H2...O4 at 100 %', rows)


def test_refusals(program, top):
    folder = top / 'no-dump'
    folder.mkdir()
    for n in ('lammps.lmpin', 'lammps.lmpout'):
        shutil.copy(str(FIXTURE / n), str(folder / n))
    check('error' not in tool(program, folder, 'energy', '--terms', 'Total'), 'energy: needs only the output')
    check('lammps.lammpstrj' in tool(program, folder, 'gyrate', '--group', 'all').get('error', ''),
          'gyrate: without the dump, says which file is missing')


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--program', type=Path, required=True)
    program = ap.parse_args().program.resolve()
    test_description()
    with tempfile.TemporaryDirectory() as t:
        folder = Path(t) / 'water2'
        shutil.copytree(str(FIXTURE), str(folder))
        test_energy(program, folder)
        test_trajectory(program, folder)
        test_refusals(program, Path(t))
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
