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
sys.path.insert(0, str(REPO / 'tests/parsers'))
from eccejobmonitor_sim import read_desc, replay, run_parser, parse_parser_output   # noqa: E402

PACK = REPO / 'packs/OpenMolcas'
DATA = REPO / 'tests/packs/openmolcas'
ENV = dict(os.environ, PYTHONPATH=str(REPO / 'scripts/parsers'))
WATER = 'O 0.0 0.0 0.1173\nH 0.0 0.7572 -0.4692\nH 0.0 -0.7572 -0.4692\n'
OH = 'O 0.0 0.0 0.0\nH 0.0 0.0 0.97\n'
MB = {'ES.Theory.OpenMolcas.Basis': 'ANO-S-MB'}
CAS = dict(MB, **{'ES.Theory.CAS.Electrons': '4', 'ES.Theory.CAS.Orbitals': '4'})
H2CO = 'C 0.0 0.0 -0.529\nO 0.0 0.0 0.677\nH 0.0 0.935 -1.113\nH 0.0 -0.935 -1.113\n'
H2CO_CAS = {'ES.Theory.OpenMolcas.Basis': 'ANO-S-VDZP', 'ES.Theory.CAS.Electrons': '4', 'ES.Theory.CAS.Orbitals': '3',
            'ES.Theory.CAS.Roots': '3'}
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
    # Formaldehyde, three states of CASSCF(4,3) (n, pi, pi*): n->pi* is dark, pi->pi* bright.
    'h2co_sacasscf': ('CASSCF', 'Energy', 1, H2CO, H2CO_CAS),
    'h2co_mscaspt2': ('CASPT2', 'Energy', 1, H2CO, dict(H2CO_CAS, **{'ES.Theory.CASPT2.Kind': 'MS-CASPT2'})),
    'h2co_sscaspt2': ('CASPT2', 'Energy', 1, H2CO, dict(H2CO_CAS, **{'ES.Theory.CASPT2.Kind': 'SS-CASPT2'})),
    'wrong_input': ('RHF', 'Energy', 1, WATER, {'ES.Theory.OpenMolcas.Basis': 'NoSuchBasis'}),
}
# H2 pulled apart, RHF and CASSCF(2,2)/cc-pVDZ: the textbook case of one configuration failing.
H2_CAS = {'ES.Theory.OpenMolcas.Basis': 'cc-pVDZ', 'ES.Theory.CAS.Electrons': '2', 'ES.Theory.CAS.Orbitals': '2'}
H2_BONDS = ('074', '15', '30')
for _r in H2_BONDS:
    for _theory in ('RHF', 'CASSCF'):
        CASES['h2_%s_%s' % (_theory.lower(), _r)] = (_theory, 'Energy', 1, 'H 0.0 0.0 0.0\nH 0.0 0.0 %s.%s\n'
                                                     % (_r[0], _r[1:]), H2_CAS)
# What the Theory Details dialog shows, in the order it shows it.
LABELS = ['Basis set:', 'Electrons in the active orbitals:', 'Active orbitals:', 'States averaged (equal weights):',
          'UV-vis spectrum of the states (RASSI)',
          'The other electrons fill doubly occupied (inactive) orbitals; ECCE counts them. '
          'Theory CASPT2 adds second-order perturbation theory on top of CASSCF. '
          'With two or more states, RASSI adds their oscillator strengths for the UV-vis Spectrum '
          '(with CASPT2 energies for theory CASPT2).',
          'With several states:', 'IPEA shift:', 'Imaginary shift:',
          'The IPEA shift is 0.25 hartree as usual; 0 switches it off.', 'Max. Iterations:', 'Memory, whole job:']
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
    # Each block by itself, in a directory of its own: no side file reaches another block.
    scratch = tempfile.TemporaryDirectory(prefix='ecce-molcas-parse-')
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
                                 stdout=subprocess.PIPE, universal_newlines=True, check=True,
                                 cwd=tempfile.mkdtemp(dir=scratch.name)).stdout
            for key, values, unit in re.findall(r'^key: (\w+)\n.*?^values:\n(.*?)\nunits:\n(\S+)\nEND', out, re.M | re.S):
                found.setdefault(key, []).append([float(v) for v in values.split()])
    scratch.cleanup()
    return found


def delivered(name, runtype, theory):
    """{key: [values of each block]} as the job monitor sends the blocks to one parse
    directory, with the client's arguments: side files pass from block to block."""
    result = replay(read_desc(str(PACK / 'parsers/openmolcas.desc')), str(DATA / (name + '.molcasout')))
    # Blocks sent as they come first, then the held-back ones at the end, in desc order.
    order = sorted((b for b in result.blocks if b.delivered),
                   key=lambda b: (b.buffered, b.entry.line if b.buffered else b.begin_line))
    found = {}
    with tempfile.TemporaryDirectory(prefix='ecce-molcas-replay-') as work:
        for block in order:
            out = run_parser(str(PACK / 'parsers'), block.entry, block, ('.', runtype, 'X', theory, '0'), work)[0]
            for key, values in re.findall(r'^key: (\w+)\n.*?^values:\n(.*?)\nunits:', out, re.M | re.S):
                found.setdefault(key, []).append([float(v) for v in values.split()])
    return found


def stored(name):
    """(the last value of each key the job monitor stores, lines that start more than one block).
    Unlike parse(), this lets one output line start only one block, as eccejobmonitor does."""
    result = replay(read_desc(str(PACK / 'parsers/openmolcas.desc')), str(DATA / (name + '.molcasout')))
    found = {}
    # Blocks sent as they come first, then the held-back ones at the end, in desc order.
    order = sorted((b for b in result.blocks if b.delivered),
                   key=lambda b: (b.buffered, b.entry.line if b.buffered else b.begin_line))
    for block in order:
        out = run_parser(str(PACK / 'parsers'), block.entry, block)[0]
        for key, values in re.findall(r'^key: (\w+)\n.*?^values:\n(.*?)\nunits:', out, re.M | re.S):
            found[key] = [float(v) for v in values.split()]
    return found, result.ambiguous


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
    trace = delivered('water_rhf_opt', 'Geometry', 'RHF')
    check(len(trace['TEVEC']) == 4 and len(trace['GEOMTRACE']) == 4, 'a step for each geometry but the first, and the final structure',
          {k: len(v) for k, v in trace.items()})
    check(abs(trace['TEVEC'][-2][0] - -75.93617814) < 1e-8 and abs(trace['TEVEC'][0][0] - -75.93570554) < 1e-8,
          'the energies are those of steps 2 to 4', trace['TEVEC'])
    check(len(trace['GEOMTRACE'][0]) == 9 and abs(trace['GEOMTRACE'][-2][2] - 0.145973) < 1e-6, 'the geometries are in Angstrom',
          trace['GEOMTRACE'])
    # The converged step moves the atoms a little more; &LAST_ENERGY's energy there is the TE.
    check(abs(trace['GEOMTRACE'][-1][2] - 0.145895) < 1e-6 and abs(trace['GEOMTRACE'][-1][4] - 0.832074) < 1e-6
          and trace['TEVEC'][-1] == trace['TE'][-1] and abs(trace['TE'][-1][0] - -75.9361781488) < 1e-9,
          'the last frame is the final structure, with the energy of &LAST_ENERGY', (trace['GEOMTRACE'][-1], trace['TEVEC'][-1]))
    check('TEVEC' not in delivered('water_rhf', 'Energy', 'RHF'), 'no trace energy for a single point')
    # GEOMTRACE is a series of tables: a size without the frame count ("3 3") is refused by
    # the client without a word, and the row labels name the elements (as cp2k.geomtrace).
    lines = text.splitlines(True)
    start = next(n for n, line in enumerate(lines) if 'Nuclear coordinates for the next iteration / angstrom' in line)
    block = subprocess.run([sys.executable, str(PACK / 'parsers/openmolcas.results')], input=''.join(lines[start:start + 8]),
                           stdout=subprocess.PIPE, universal_newlines=True, check=True).stdout
    check(bool(re.search(r'^size:\n1 3 3\nrowlabels:\nO H H\n', block, re.M)),
          'a geometry is one frame of 3 atoms, rows named by element', block)
    check(abs(opt['TE'][-1][0] - printed('water_rhf_opt', r'^::\s+Total SCF')[-1]) < 1e-9
          and opt['TE'][-1][0] < opt['ESCF'][-1][0] + 1e-9, 'the energy of the last SCF, at the optimised geometry', opt)
    check(abs(opt['TE'][-1][0] - -75.9361781488) < 1e-9, 'the optimised energy', opt['TE'])
    copt = parse('water_casscf_opt')
    ctrace = delivered('water_casscf_opt', 'Geometry', 'CASSCF')
    check(near(copt.get('TE'), [-75.94994836]) and len(ctrace['GEOMTRACE']) == len(ctrace['TEVEC']) > 1
          and near(ctrace['TEVEC'], [-75.94994836]), 'CASSCF optimisation, the last frame at the CASSCF energy', ctrace)

    # The progress lines of the desc against the lines of the output.
    progress = re.findall(r'^\[PROGRESS\]\nBegin=(.*)$', (PACK / 'parsers/openmolcas.desc').read_text(), re.M)
    counts = [sum(1 for line in text.splitlines() if re.search(p, line)) for p in progress]
    # The table of steps is printed again at each step, so a step is matched by several lines.
    steps = {re.search(progress[1], line).group(1) for line in text.splitlines() if re.search(progress[1], line)}
    check(counts[0] >= 7 and steps == {'1', '2', '3', '4'} and counts[2] == 1, 'progress lines of an optimisation', counts)

    # H2: RHF and CASSCF agree near the minimum and part as the bond breaks; the second natural
    # orbital fills up; at 3 A CASSCF is close to two H atoms (2 x -0.49928 hartree in cc-pVDZ).
    rhf = [parse('h2_rhf_' + r) for r in H2_BONDS]
    cas = [parse('h2_casscf_' + r) for r in H2_BONDS]
    for r, a, b in zip(H2_BONDS, rhf, cas):
        check(near(a.get('TE'), printed('h2_rhf_' + r, r'^::\s+Total SCF')) and 'ECAS' not in a, 'H2 RHF energy at ' + r, a)
        check(near(b.get('TE'), printed('h2_casscf_' + r, r'^::\s+RASSCF root')) and near(b.get('ESCF'), a['TE'][-1])
              and b.get('NOOCC') and len(b['NOOCC'][0]) == 2 and abs(sum(b['NOOCC'][0]) - 2) < 1e-4,
              'H2 CASSCF energy and two occupations at ' + r, b)
    gap = [a['TE'][-1][0] - b['TE'][-1][0] for a, b in zip(rhf, cas)]
    check(0 < gap[0] < 0.03 < gap[1] < gap[2], 'H2: the CASSCF energy falls below RHF as the bond breaks', gap)
    check(abs(cas[2]['TE'][-1][0] - 2 * -0.49928) < 0.002, 'H2 at 3 A is two H atoms', cas[2]['TE'])
    # What the job monitor really stores: every energy, and the best one as the total energy.
    for r in H2_BONDS:
        for theory, keys in (('rhf', ('TE', 'ESCF')), ('casscf', ('TE', 'ESCF', 'ECAS', 'NOOCC', 'MCSTATES'))):
            name = 'h2_%s_%s' % (theory, r)
            got, ambiguous = stored(name)
            best = printed(name, r'^::\s+Total SCF' if theory == 'rhf' else r'^::\s+RASSCF root')[-1]
            check(all(k in got for k in keys) and not ambiguous and abs(got['TE'][0] - best) < 1e-7
                  and abs(got['ESCF'][0] - printed(name, r'^::\s+Total SCF')[-1]) < 1e-7
                  and (theory == 'rhf' or abs(got['ECAS'][0] - best) < 1e-7),
                  'job monitor stores ' + ' '.join(keys) + ' of ' + name, (sorted(got), ambiguous[:2]))
    second = [b['NOOCC'][0][1] for b in cas]
    check(second[0] < 0.05 < second[1] < second[2], 'H2: the antibonding orbital fills as the bond breaks', second)
    with tempfile.TemporaryDirectory() as folder:
        work = Path(folder) / 'h2_casscf_30.molcasout'
        work.write_text((DATA / work.name).read_text())
        done = subprocess.run([sys.executable, str(PACK / 'parsers/openmolcas.expt'), str(work)])
        param = work.with_suffix('.param').read_text() if done.returncode == 0 else ''
        frag = work.with_suffix('.frag').read_text() if done.returncode == 0 else ''
        check('Theory:\tCASSCF\n' in param and 'ES.Theory.CAS.Electrons:\t2\n' in param
              and 'ES.Theory.CAS.Orbitals:\t2\n' in param and 'ES.Theory.OpenMolcas.Basis:\tcc-pVDZ\n' in param
              and ' H 0.000000 0.000000 3.000000\n' in frag, 'import of H2 CASSCF', param + frag)

    # The UV-vis spectrum from RASSI: excitations from the lowest state in eV, checked against the
    # total energies printed in hartree, and the length-gauge oscillator strengths.
    def excitations(name, pattern):
        energies = printed(name, pattern)
        return [(e - energies[0]) * 27.211386245988 for e in energies[1:]]

    for name, pattern, bright in (('h2co_sacasscf', r'^::\s+RASSCF root number', 0.491512986),
                                  ('h2co_mscaspt2', r'^::\s+MS-CASPT2 Root', 0.427423983),
                                  ('h2co_sscaspt2', r'^::\s+CASPT2 Root', 0.419008140)):
        got = parse(name)
        want = excitations(name, pattern)
        check(near(got.get('EXCIENERGY'), want, 1e-5)
              and near(got.get('EXCIENERGY'), excitations(name, r'^::\s+RASSI State'), 1e-6),
              'excitation energies of ' + name + ' in eV', (got.get('EXCIENERGY'), want))
        check(near(got.get('EXCIOSC'), [0.0, bright], 1e-9), name + ': n->pi* is dark, pi->pi* is bright',
              got.get('EXCIOSC'))
        check(3.5 < want[0] < 4.5 and 9 < want[1] < 12, name + ': n->pi* near 4 eV, pi->pi* at 9-12 eV', want)
        found, ambiguous = stored(name)
        check(near([found.get('EXCIENERGY', [])], want, 1e-5) and near([found.get('EXCIOSC', [])], [0.0, bright], 1e-9)
              and not ambiguous and abs(found.get('TE', [0])[0] - printed(name, pattern)[0]) < 1e-7,
              'job monitor stores the spectrum and keeps the total energy of ' + name, (sorted(found), ambiguous[:2]))
    ms = parse('water_mscaspt2')
    check(near(ms.get('EXCIOSC'), [0.00645890854], 1e-9)
          and near(ms.get('EXCIENERGY'), excitations('water_mscaspt2', r'^::\s+MS-CASPT2 Root'), 1e-5),
          'one excitation of water', ms.get('EXCIENERGY'))
    lines = (DATA / 'h2co_sacasscf.molcasout').read_text().splitlines(True)
    start = next(n for n, line in enumerate(lines) if re.match(r'^\s{20,}&RASSI\s*$', line))
    block = subprocess.run([sys.executable, str(PACK / 'parsers/openmolcas.results')], input=''.join(lines[start:]),
                           stdout=subprocess.PIPE, universal_newlines=True, check=True).stdout
    # A vector's size is one number, with a row label for each state.
    check(all(re.search(r'^key: %s\nsize:\n2\nrowlabels:\n1 2\n' % k, block, re.M)
              for k in ('EXCIENERGY', 'EXCIOSC', 'EXCISYM'))
          and re.search(r'^key: EXCISYM\n.*?^values:\nSinglet Singlet\nEND', block, re.M | re.S),
          'spectrum vectors of two states, both singlets', block)
    for what, case in (('one state', ('CASSCF', 'Energy', 1, H2CO, dict(H2CO_CAS, **{'ES.Theory.CAS.Roots': '1'}))),
                       ('the box unticked', ('CASSCF', 'Energy', 1, H2CO,
                                             dict(H2CO_CAS, **{'ES.Theory.CAS.Spectrum': '0'}))),
                       ('an SCF', ('RHF', 'Energy', 1, H2CO, H2CO_CAS))):
        with tempfile.TemporaryDirectory() as folder:
            rc, out, deck = generate(Path(folder), case)
        check(rc == 0 and '&RASSI' not in deck, 'no RASSI with ' + what, out + deck)
    with tempfile.TemporaryDirectory() as folder:
        rc, out, deck = generate(Path(folder), ('CASSCF', 'Geometry', 1, H2CO, H2CO_CAS))
    check(rc == 0 and deck.rstrip().endswith('>>> END DO\n&RASSI'), 'the spectrum of an optimisation is at the last geometry',
          out + deck)

    # The dialog says in plain words what each number is.
    shown = re.findall(r'^\s*(?:int|float|combo|check|note)\s.*?label="([^"]*)"',
                       (PACK / 'codereg/openmolcastheory.dlg').read_text(), re.M)
    check(shown == LABELS, 'Theory Details labels', '\n'.join(shown))

    for name in ('wrong_input',):
        check('TE' not in parse(name), 'no energy from ' + name)
        check('Happy landing' not in (DATA / (name + '.molcasout')).read_text(), name + ' does not end normally')
    check('Happy landing' in (DATA / 'water_rhf.molcasout').read_text(), 'a normal end says so')
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
