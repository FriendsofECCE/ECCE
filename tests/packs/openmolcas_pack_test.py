#!/usr/bin/env python3
"""The OpenMolcas pack (#1540): it builds; ai.openmolcas writes the inputs of
tests/packs/openmolcas (--write renews them), whose outputs are from OpenMolcas
25.02 (`pymolcas x.molcasin > x.molcasout`, nothing edited); openmolcas.desc and
openmolcas.results read those outputs; openmolcas.expt imports them.  The values
are compared with the numbers on the lines OpenMolcas prints them on.
"""
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from packs_lib import Checker, REPO         # noqa: E402

PACK = REPO / 'packs/OpenMolcas'
DATA = REPO / 'tests/packs/openmolcas'
ENV = dict(os.environ, PYTHONPATH=str(REPO / 'scripts/parsers'))
WATER = 'O 0.0 0.0 0.1173\nH 0.0 0.7572 -0.4692\nH 0.0 -0.7572 -0.4692\n'
OH = 'O 0.0 0.0 0.0\nH 0.0 0.0 0.97\n'
MB = {'ES.Theory.OpenMolcas.Basis': 'ANO-S-MB'}
CAS = dict(MB, **{'ES.Theory.CAS.Electrons': '4', 'ES.Theory.CAS.Orbitals': '4'})
# name: (theory, runtype, multiplicity, atoms, settings)
CASES = {
    'water_rhf': ('RHF', 'Energy', 1, WATER, MB),
    'water_rhf_opt': ('RHF', 'Geometry', 1, WATER, MB),
    'hydroxyl_uhf': ('UHF', 'Energy', 2, OH, MB),
    'water_casscf': ('CASSCF', 'Energy', 1, WATER, CAS),
    'water_casscf_opt': ('CASSCF', 'Geometry', 1, WATER, CAS),
    'water_caspt2': ('CASPT2', 'Energy', 1, WATER, dict(CAS, **{'ES.Theory.CASPT2.Kind': 'SS-CASPT2'})),
    'water_mscaspt2': ('CASPT2', 'Energy', 1, WATER, dict(CAS, **{'ES.Theory.CAS.Roots': '2',
                                                                  'ES.Theory.CASPT2.Kind': 'MS-CASPT2'})),
    'wrong_input': ('RHF', 'Energy', 1, WATER, {'ES.Theory.OpenMolcas.Basis': 'NoSuchBasis'}),
}
check = Checker()


def generate(work, case):
    theory, runtype, mult, atoms, more = case
    values = dict({'title': 'test', 'Charge': '0', 'Category': 'X', 'Theory': theory, 'RunType': runtype,
                   'ES.ChemSys.Multiplicity': str(mult)}, **more)
    (work / 'c.param').write_text(''.join('%s: %s\n' % v for v in values.items()))
    (work / 'c.frag').write_text('title: test\nnum_atoms: %d\natom_info: symbol cart\natom_list:\n%s'
                                 % (atoms.count('\n'), atoms))
    (work / 'c.basis').write_text('')
    (work / 'c.in').write_text((PACK / 'parsers/openmolcas.tpl').read_text())
    done = subprocess.run([sys.executable, str(PACK / 'parsers/ai.openmolcas'), '-p', '-f', '-b', '-n', 'c', '-t', 'c.in'],
                          cwd=str(work), env=ENV, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
    return done.returncode, done.stdout, (work / 'c.in').read_text()


def parse(name):
    """{key: [values of each block]}, with openmolcas.desc's own patterns."""
    lines = (DATA / (name + '.molcasout')).read_text().splitlines(True)
    found = {}
    for entry in re.findall(r'^\[(?!PROGRESS|END)\w+\].*?^\[END\]', (PACK / 'parsers/openmolcas.desc').read_text(), re.M | re.S):
        spec = dict(re.findall(r'^(\w+)=(.*)$', entry, re.M))
        starts = [n for n, line in enumerate(lines) if re.search(spec['Begin'], line)]
        for start in starts if spec['Frequency'] == 'all' else starts[-1:]:
            end = start + int(spec.get('Lines', 0))
            if 'End' in spec:
                end = start + 1
                while end < len(lines) and not re.search(spec['End'], lines[end]):
                    end += 1
                end += 1
            out = subprocess.run([sys.executable, str(PACK / 'parsers' / spec['Script'])], input=''.join(lines[start:end]),
                                 stdout=subprocess.PIPE, universal_newlines=True, check=True).stdout
            for key, values, unit in re.findall(r'^key: (\w+)\n.*?^values:\n(.*?)\nunits:\n(\S+)\nEND', out, re.M | re.S):
                found.setdefault(key, []).append([float(v) for v in values.split()])
    return found


def printed(name, pattern):
    """The number at the end of each line of the output that matches pattern."""
    return [float(line.split()[-1]) for line in (DATA / (name + '.molcasout')).read_text().splitlines()
            if re.search(pattern, line)]


def main():
    with tempfile.TemporaryDirectory() as folder:
        work = Path(folder)
        for name, case in CASES.items():
            rc, out, deck = generate(work, case)
            if '--write' in sys.argv:
                (DATA / (name + '.molcasin')).write_text(deck)
            check(rc == 0 and deck == (DATA / (name + '.molcasin')).read_text(), 'input of ' + name, out + deck)
        if '--write' in sys.argv:
            return 0

        # Mistakes the generator catches before a job is started.
        for what, case, text in (
                ('RHF of a doublet', ('RHF', 'Energy', 2, OH, MB), 'choose UHF'),
                ('an odd number of electrons in a singlet', ('RHF', 'Energy', 1, OH, MB), 'cannot have multiplicity'),
                ('more active electrons than the molecule has', ('CASSCF', 'Energy', 1, WATER, dict(CAS, **{'ES.Theory.CAS.Electrons': '12'})),
                 'active electrons'),
                ('active electrons that leave an odd number', ('CASSCF', 'Energy', 1, WATER,
                                                                dict(CAS, **{'ES.Theory.CAS.Electrons': '3'})), 'odd'),
                ('electrons that do not fit the orbitals', ('CASSCF', 'Energy', 1, WATER,
                                                            dict(CAS, **{'ES.Theory.CAS.Orbitals': '1'})), 'do not fit'),
                ('a CASPT2 geometry', ('CASPT2', 'Geometry', 1, WATER, CAS), 'numerical gradients')):
            rc, out, deck = generate(work, case)
            check(rc != 0 and text in out, what + ' says why not', out)

        out = subprocess.run([sys.executable, str(REPO / 'tools/packs/build_pack.py'), str(PACK / 'pack.txt'), folder],
                             stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
        check(out.returncode == 0 and list(work.glob('OpenMolcas-*.zip')), 'the pack builds', out.stdout)

        for name, theory in (('water_rhf', 'RHF'), ('hydroxyl_uhf', 'UHF'), ('water_casscf_opt', 'CASSCF'),
                             ('water_mscaspt2', 'CASPT2')):
            (work / (name + '.molcasout')).write_text((DATA / (name + '.molcasout')).read_text())
            done = subprocess.run([sys.executable, str(PACK / 'parsers/openmolcas.expt'), str(work / (name + '.molcasout'))])
            param = (work / (name + '.param')).read_text() if done.returncode == 0 else ''
            frag = (work / (name + '.frag')).read_text() if done.returncode == 0 else ''
            check('Theory:\t%s\n' % theory in param and 'num_atoms:\t%d\n' % (2 if 'hydroxyl' in name else 3) in frag,
                  'import of ' + name, param + frag)
        param = (work / 'water_mscaspt2.param').read_text()
        check('ES.Theory.CAS.Roots:\t2\n' in param and 'ES.Theory.CAS.Electrons:\t4\n' in param
              and 'ES.Theory.CASPT2.Kind:\tMS-CASPT2\n' in param, 'import of the active space', param)
        check('ES.ChemSys.Multiplicity:\t2\n' in (work / 'hydroxyl_uhf.param').read_text(), 'import of the multiplicity')
        check('RunType:\tGeometry\n' in (work / 'water_casscf_opt.param').read_text(), 'import of the run type')
        check(' O 0.000000 0.000000 0.117300\n' in (work / 'water_rhf.frag').read_text(), 'import of the geometry',
              (work / 'water_rhf.frag').read_text())

    def near(got, want, tol=1e-7):
        return bool(got) and len(got[-1]) == len(want) and all(abs(a - b) < tol for a, b in zip(got[-1], want))

    # The numbers are the ones OpenMolcas prints; the first is also written here in full.
    scf = parse('water_rhf')
    check(near(scf.get('TE'), [-75.9216080838]) and near(scf.get('TE'), printed('water_rhf', r'^::\s+Total SCF')),
          'SCF energy is the total energy', scf)
    check(near(scf.get('ESCF'), [-75.9216080838]) and 'ECAS' not in scf and 'ECASPT2' not in scf, 'SCF energy', scf)
    uhf = parse('hydroxyl_uhf')
    check(near(uhf.get('TE'), printed('hydroxyl_uhf', r'^::\s+Total SCF')) and uhf['TE'][0][0] < -75.3, 'UHF energy', uhf)
    cas = parse('water_casscf')
    check(near(cas.get('TE'), [-75.93307874]) and near(cas.get('ECAS'), printed('water_casscf', r'^::\s+RASSCF root')),
          'CASSCF energy replaces the SCF energy as the total', cas)
    check(near(cas.get('ESCF'), [-75.9216080838]) and near(cas.get('MCSTATES'), [-75.93307874]), 'CASSCF run has both', cas)
    check(cas.get('NOOCC') and len(cas['NOOCC'][0]) == 4 and abs(sum(cas['NOOCC'][0]) - 4) < 1e-4 and cas['NOOCC'][0][0] > 1.9,
          'occupations of 4 active orbitals add up to 4 electrons', cas)
    pt = parse('water_caspt2')
    check(near(pt.get('TE'), [-75.95714844]) and near(pt.get('ECASPT2'), [-75.95714844])
          and near(pt.get('ECAS'), [-75.93307874]) and near(pt.get('CASPT2STATES'), [-75.95714844]),
          'CASPT2 energy', pt)
    ms = parse('water_mscaspt2')
    check(near(ms.get('MCSTATES'), [-75.93003468, -75.46886680]) and near(ms.get('CASPT2STATES'), [-75.95586020, -75.49515428]),
          'two states, CASSCF and MS-CASPT2', ms)
    check(near(ms.get('TE'), [-75.95586020]) and near(ms.get('ECASPT2'), [-75.95586020]), 'the first state is the energy', ms)
    check(near([[ms['MCSTATES'][0][0]]], printed('water_mscaspt2', r'^::\s+RASSCF root number\s+1')[:1]),
          'state energy is the printed one')
    check(len(ms['NOOCC'][0]) == 4 and abs(ms['NOOCC'][0][0] - 1.988378) < 1e-6, 'occupations of the first state', ms)

    opt = parse('water_rhf_opt')
    text = (DATA / 'water_rhf_opt.molcasout').read_text()
    steps = len(opt['TEVEC'])
    check(steps == 3 and len(opt['GEOMTRACE']) == 3, 'a step for each geometry but the first', {k: len(v) for k, v in opt.items()})
    check(abs(opt['TEVEC'][-1][0] - -75.93617814) < 1e-8 and abs(opt['TEVEC'][0][0] - -75.93570554) < 1e-8,
          'the energies are those of steps 2 to 4', opt['TEVEC'])
    check(len(opt['GEOMTRACE'][0]) == 9 and abs(opt['GEOMTRACE'][-1][2] - 0.145973) < 1e-6, 'the geometries are in Angstrom',
          opt['GEOMTRACE'])
    check(abs(opt['TE'][0][0] - printed('water_rhf_opt', r'^::\s+Total SCF')[-1]) < 1e-9
          and opt['TE'][0][0] < opt['ESCF'][0][0] + 1e-9, 'the energy of the last SCF, at the optimised geometry', opt)
    check(abs(opt['TE'][0][0] - -75.9361781488) < 1e-9, 'the optimised energy', opt['TE'])
    copt = parse('water_casscf_opt')
    check(near(copt.get('TE'), [-75.94994836]) and len(copt['GEOMTRACE']) == len(copt['TEVEC']) > 1, 'CASSCF optimisation', copt)

    # The progress lines of the desc against the lines of the output.
    progress = re.findall(r'^\[PROGRESS\]\nBegin=(.*)$', (PACK / 'parsers/openmolcas.desc').read_text(), re.M)
    counts = [sum(1 for line in text.splitlines() if re.search(p, line)) for p in progress]
    # The table of steps is printed again at each step, so a step is matched by several lines.
    steps = {re.search(progress[1], line).group(1) for line in text.splitlines() if re.search(progress[1], line)}
    check(counts[0] >= 7 and steps == {'1', '2', '3', '4'} and counts[2] == 1, 'progress lines of an optimisation', counts)

    for name in ('wrong_input',):
        check('TE' not in parse(name), 'no energy from ' + name)
        check('Happy landing' not in (DATA / (name + '.molcasout')).read_text(), name + ' does not end normally')
    check('Happy landing' in (DATA / 'water_rhf.molcasout').read_text(), 'a normal end says so')
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
