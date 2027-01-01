#!/usr/bin/env python3
"""The ionic conductivity of a LAMMPS run uses the charges of its data file: a stored run
of two Mg2+ and four Cl- (fixtures/mgcl2), where Mg2+ must count with q^2 = 4 in
Nernst-Einstein, sigma = (1/(V k T)) sum_i n_i q_i^2 D_i, checked by hand from the
diffusion coefficients the analysis reports.

  conductivity_test.py --program mdanalysis
"""
import argparse
import json
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

from systems import PARSERS, REPO, Checker

check = Checker()
FIXTURE = Path(__file__).resolve().parent / 'fixtures' / 'mgcl2'
WATER = Path(__file__).resolve().parent / 'fixtures' / 'water2'
E, KB = 1.602176634e-19, 1.380649e-23
T, VOLUME = 300.0, (3.0e-9) ** 3          # K, m^3 (the 30 A box)


def tool(program, folder, *args):
    env = dict(os.environ, ECCE_MDANALYSIS=str(program))
    done = subprocess.run([sys.executable, str(REPO / 'scripts/ecce_gmxanalysis.py'), str(folder), 'conductivity',
                           '--ref', 'element:Mg', '--sel', 'element:Cl', '--temperature', '%g' % T, *args, '--json'],
                          env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, universal_newlines=True)
    try:
        return json.loads(done.stdout.splitlines()[-1])
    except (ValueError, IndexError):
        return {'error': done.stdout + done.stderr}


def summary(res, name):
    return next((s['value'] for s in res.get('summary', []) if s['name'] == name), None)


def by_hand(res, q_cation, q_anion):
    """Nernst-Einstein from the reported counts and diffusion coefficients (10^-5 cm^2/s)."""
    n = (summary(res, 'cations'), summary(res, 'anions'))
    d = [summary(res, 'diffusion coefficient of the %s' % k) for k in ('cations', 'anions')]
    if None in n or None in d:
        return None
    return E * E / (VOLUME * KB * T) * (n[0] * q_cation ** 2 * d[0] * 1e-9 + n[1] * q_anion ** 2 * d[1] * 1e-9)


def near(a, b, rel=1e-5):
    return a is not None and b is not None and abs(a - b) <= rel * abs(b)


def described(deck):
    return subprocess.run([sys.executable, str(PARSERS / 'lammps_mdsystem.py'), str(deck), '--charges'],
                          stdout=subprocess.PIPE, universal_newlines=True).stdout


def test_description():
    lines = described(FIXTURE / 'lammps.lmpin').splitlines()
    q = [float(l.split()[2]) for l in lines if l.startswith('charge ')]
    check(q == [2, 2, -1, -1, -1, -1], 'description: --charges gives the charge of each atom of the data file', lines)
    plain = subprocess.run([sys.executable, str(PARSERS / 'lammps_mdsystem.py'), str(FIXTURE / 'lammps.lmpin')],
                           stdout=subprocess.PIPE, universal_newlines=True).stdout
    check('charge ' not in plain, 'description: no charge lines unless asked (mdanalysis refuses them)', plain)
    water = [float(l.split()[2]) for l in described(WATER / 'lammps.lmpin').splitlines() if l.startswith('charge ')]
    check(len(water) == 6 and abs(sum(water[:3])) < 1e-9 and abs(water[0] + 0.8476) < 1e-9,
          'description: the charges of a molecule (SPC/E water) sum to zero', water)


def test_conductivity(program, folder):
    res = tool(program, folder)
    if not check('error' not in res, 'conductivity: ran', res.get('error')):
        return
    note = next((n for n in res['notes'] if n.startswith('Charges used')), '')
    check('Mg +2' in note and 'Cl -1' in note and 'from the topology' in note,
          'conductivity: Mg +2 and Cl -1, from the data file of the run', note)
    check(summary(res, 'cations') == 2 and summary(res, 'anions') == 4, 'conductivity: two cations, four anions',
          res.get('summary'))
    sigma = summary(res, 'conductivity, Nernst-Einstein')
    check(near(sigma, by_hand(res, 2, -1)), 'conductivity: Nernst-Einstein counts Mg2+ with q^2 = 4 (by hand)',
          (sigma, by_hand(res, 2, -1)))
    check(not near(sigma, by_hand(res, 1, -1), 1e-3), 'conductivity: not the value of +1/-1 ions',
          (sigma, by_hand(res, 1, -1)))
    typed = tool(program, folder, '--charge-ref', '2', '--charge-sel', '-1')
    check(near(summary(typed, 'conductivity, Nernst-Einstein'), sigma) and
          near(summary(typed, 'conductivity, collective'), summary(res, 'conductivity, collective')),
          'conductivity: the same as with +2 and -1 typed', (typed.get('summary'), res.get('summary')))


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--program', type=Path, required=True)
    program = ap.parse_args().program.resolve()
    test_description()
    with tempfile.TemporaryDirectory() as t:
        folder = Path(t) / 'mgcl2'
        shutil.copytree(str(FIXTURE), str(folder))
        test_conductivity(program, folder)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
