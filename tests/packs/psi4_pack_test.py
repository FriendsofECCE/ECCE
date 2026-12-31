#!/usr/bin/env python3
"""The Psi4 pack (#1052; frequencies, coupled cluster and excited states #1613): it builds; ai.psi4 writes the inputs of
tests/packs/psi4 (--write renews them), whose outputs are from Psi4 1.11;
psi4.desc and psi4.results read those outputs; psi4.expt imports them.
"""
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from packs_lib import Checker, REPO         # noqa: E402

PACK = REPO / 'packs/Psi4'
DATA = REPO / 'tests/packs/psi4'
ENV = dict(os.environ, PYTHONPATH=str(REPO / 'scripts/parsers'))
WATER = 'O 0.0 0.0 0.1173\nH 0.0 0.7572 -0.4692\nH 0.0 -0.7572 -0.4692\n'
AMMONIA = 'N 0.0 0.0 0.115\nH 0.0 0.9397 -0.2683\nH 0.8138 -0.4699 -0.2683\nH -0.8138 -0.4699 -0.2683\n'
# The atoms of the two molecules are mixed on purpose.
DIMER = ('O -1.551007 -0.114520 0.0\nO 1.350625 0.111469 0.0\nH -1.934259 0.762503 0.0\n'
         'H -0.599677 0.040712 0.0\nH 1.680398 -0.373741 -0.758561\nH 1.680398 -0.373741 0.758561\n')
DZ = 'library cc-pvdz\n'
OWN = ('basis {\nassign ecce\n[ ecce ]\nspherical\n****\n'
       'O 0\nS 3 1.00\n 130.70932 0.15432897\n 23.808861 0.53532814\n 6.4436083 0.44463454\n'
       'S 3 1.00\n 5.0331513 -0.09996723\n 1.1695961 0.39951283\n 0.3803890 0.70011547\n'
       'P 3 1.00\n 5.0331513 0.15591627\n 1.1695961 0.60768372\n 0.3803890 0.39195739\n****\n'
       'H 0\nS 3 1.00\n 3.4252509 0.15432897\n 0.6239137 0.53532814\n 0.1688554 0.44463454\n****\n}\n')
# A set for each element, as std2Psi4 names them; Psi4 picks the fitting sets.
MIXED = 'basis {\nassign O aug-cc-pvdz\nassign H cc-pvdz\n}\n'
HI = 'basis {\nassign I def2-tzvp\nassign H def2-svp\n}\n'
SVP = 'library def2-svp\n'
H2CO = 'C 0.0 0.0 -0.5297\nO 0.0 0.0 0.6750\nH 0.0 0.9367 -1.1168\nH 0.0 -0.9367 -1.1168\n'
TD = {'ES.Theory.DFT.XCFunctionals': 'PBE0', 'ES.Theory.TDDFT.Use': '1', 'ES.Theory.TDDFT.NStates': '5'}
# name: (category, theory, runtype, multiplicity, atoms, fragments, basis, settings)
CASES = {
    'water_hf': ('SCF', 'RHF', 'Energy', 1, WATER, '', DZ, {}),
    'water_b3lyp_opt': ('DFT', 'RDFT', 'Geometry', 1, WATER, '', DZ, {}),
    'ammonia_mp2': ('MP2', 'RMP2', 'Energy', 1, AMMONIA, '', DZ, {}),
    'hydroxyl_uhf': ('SCF', 'UHF', 'Energy', 2, 'O 0.0 0.0 0.0\nH 0.0 0.0 0.97\n', '', DZ, {}),
    'water_dimer_sapt0': ('SAPT', 'SAPT0', 'Energy', 1, DIMER, '121122', '', {}),
    'argon_dimer_sapt0': ('SAPT', 'SAPT0', 'Energy', 1, 'Ar 0.0 0.0 0.0\nAr 0.0 0.0 3.76\n', '12', '', {}),
    'wrong_input': ('SCF', 'RHF', 'Energy', 1, WATER, '', 'library cc-pvdx\n', {}),
    'unconverged': ('SCF', 'RHF', 'Energy', 1, WATER, '', DZ, {'ES.Theory.SCF.ConvergenceIterations': '3'}),
    'water_mixed_mp2': ('MP2', 'RMP2', 'Energy', 1, WATER, '', MIXED, {}),
    'hi_def2_hf': ('SCF', 'RHF', 'Energy', 1, 'I 0.0 0.0 0.0\nH 0.0 0.0 1.609\n', '', HI, {}),
    'own_basis': ('MP2', 'RMP2', 'Energy', 1, WATER, '', OWN, {'ES.Theory.SCF.Memory': '4'}),
    'water_hf_freq': ('SCF', 'RHF', 'Vibration', 1, WATER, '', SVP, {}),
    'water_hf_geovib': ('SCF', 'RHF', 'GeoVib', 1, WATER, '', SVP, {}),
    'water_ccsdt_conv': ('CC', 'RCCSD(T)', 'Energy', 1, WATER, '', DZ, {}),
    'water_ccsdt_df': ('CC', 'RCCSD(T)', 'Energy', 1, WATER, '', DZ, {'ES.Theory.CC.Integrals': 'Density fitting'}),
    'water_ccsd_cd': ('CC', 'RCCSD', 'Energy', 1, WATER, '', DZ, {'ES.Theory.CC.Integrals': 'Cholesky'}),
    # Psi4 has no DF coupled cluster for UHF: the choice left over from RHF is not taken.
    'hydroxyl_uccsdt': ('CC', 'UCCSD(T)', 'Energy', 2, 'O 0.0 0.0 0.0\nH 0.0 0.0 0.97\n', '', DZ,
                        {'ES.Theory.CC.Integrals': 'Density fitting'}),
    # Excited states (#1613): the lowest states in C1; N singlets and N triplets for "Singlets and triplets".
    'h2co_pbe0_tda': ('DFT', 'RDFT', 'Energy', 1, H2CO, '', SVP, dict(TD, **{'ES.Theory.TDDFT.TDA': '1'})),
    'h2co_pbe0_tddft_st': ('DFT', 'RDFT', 'Energy', 1, H2CO, '', SVP,
                           dict(TD, **{'ES.Theory.TDDFT.NStates': '3', 'ES.Theory.TDDFT.Spin': 'Singlets and triplets'})),
    'water_tdhf_triplets': ('SCF', 'RHF', 'Energy', 1, WATER, '', SVP,
                            {'ES.Theory.TDDFT.Use': '1', 'ES.Theory.TDDFT.NStates': '3', 'ES.Theory.TDDFT.Spin': 'Triplets'}),
    # An unrestricted reference has no triplets: the choice left over is not taken.
    'hydroxyl_upbe0_tda': ('DFT', 'UDFT', 'Energy', 2, 'O 0.0 0.0 0.0\nH 0.0 0.0 0.97\n', '', SVP,
                           dict(TD, **{'ES.Theory.TDDFT.NStates': '4', 'ES.Theory.TDDFT.TDA': '1',
                                       'ES.Theory.TDDFT.Spin': 'Singlets and triplets'})),
    'water_pbe0_opt_td': ('DFT', 'RDFT', 'Geometry', 1, WATER, '', SVP,
                          dict(TD, **{'ES.Theory.TDDFT.NStates': '3', 'ES.Theory.TDDFT.TDA': '1'})),
}
check = Checker()
WORDS = ("EXCISYM", "EXCITRANS")
# As PropertyInterpreter::processSize counts them; a property row's key is its first all-capitals column.
DIMENSIONS = {'PropVector': 1, 'PropVecString': 1, 'PropTSVector': 1, 'PropTSVecString': 1, 'PropTSVecVector': 2,
              'PropTable': 2, 'PropTSTable': 3, 'PropTSVecTable': 3, 'PropVecTable': 3}
CLASSES = {}
for _path in (REPO / 'data/client/config/properties', PACK / 'properties/properties'):
    for _row in _path.read_text().splitlines():
        _cols = [c for c in _row.split('\t') if c]
        _cls = [c for c in _cols if c.startswith('Prop')]
        _keys = [c for c in _cols if re.match(r'^[A-Z][A-Z0-9_]+$', c)]
        if not _row.startswith('#') and _cls and _keys:
            CLASSES.setdefault(_keys[0], _cls[0].split('<')[0])


def generate(work, case):
    category, theory, runtype, mult, atoms, frags, basis, more = case
    values = dict({'title': 'test', 'Charge': '0', 'Category': category, 'Theory': theory, 'RunType': runtype,
                   'ES.ChemSys.Multiplicity': str(mult)}, **more)
    (work / 'c.param').write_text(''.join('%s: %s\n' % v for v in values.items()))
    text = 'title: test\nnum_atoms: %d\natom_info: symbol cart\natom_list:\n%s' % (atoms.count('\n'), atoms)
    if frags:
        ids = sorted(set(frags) - {'0'})
        text += 'fragment_states: %d\n%s' % (len(ids), ''.join('%s 0 1\n' % i for i in ids))
        text += 'atom_fragment_list:\n' + ''.join(i + '\n' for i in frags)
    (work / 'c.frag').write_text(text)
    (work / 'c.basis').write_text(basis)
    (work / 'c.psi4in').write_text((PACK / 'parsers/psi4.tpl').read_text())
    done = subprocess.run([sys.executable, str(PACK / 'parsers/ai.psi4'), '-p', '-f', '-b', '-n', 'c', '-t', 'c.psi4in'],
                          cwd=str(work), env=ENV, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
    return done.returncode, done.stdout, (work / 'c.psi4in').read_text()


def parse(name):
    """{key: [values of each block]}, with psi4.desc's own patterns."""
    lines = (DATA / (name + '.psi4out')).read_text().splitlines(True)
    found = {}
    for entry in re.findall(r'^\[(?!PROGRESS|END)\w+\].*?^\[END\]', (PACK / 'parsers/psi4.desc').read_text(), re.M | re.S):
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
            for key, size, values, unit in re.findall(r'^key: (\w+)\nsize:\n(.*?)\n.*?^values:\n(.*?)\n(?:units:\n(\S+)\n)?END',
                                                      out, re.M | re.S):
                # The client refuses a block whose size has fewer numbers than its class has dimensions.
                if len(size.split()) < DIMENSIONS.get(CLASSES.get(key, ''), 0):
                    found.setdefault('refused', []).append(key)
                # EXCISYM and EXCITRANS hold words.
                found.setdefault(key, []).append([v if key in WORDS else float(v) for v in values.split()])
                found.setdefault('units', {})[key] = unit
    check(not found.get('refused'), '%s: no block the client would refuse for its size' % name, found.get('refused'))
    return found


def main():
    with tempfile.TemporaryDirectory() as folder:
        work = Path(folder)
        for name, case in CASES.items():
            rc, out, deck = generate(work, case)
            if '--write' in sys.argv:
                (DATA / (name + '.psi4in')).write_text(deck)
            check(rc == 0 and deck == (DATA / (name + '.psi4in')).read_text(), 'input of ' + name, out + deck)
        if '--write' in sys.argv:
            return 0
        for name in ('water_mixed_mp2', 'hi_def2_hf', 'own_basis'):
            deck = (DATA / (name + '.psi4in')).read_text()
            check('df_basis' not in deck, name + ': Psi4 chooses the fitting sets', deck)
        for frags, text in (('', 'needs two fragments'), ('111111', 'needs two fragments'), ('121120', 'neither fragment')):
            rc, out, deck = generate(work, CASES['water_dimer_sapt0'][:5] + (frags, '', {}))
            check(rc != 0 and text in out, 'SAPT with fragments "%s" says why not' % frags, out)

        standard = 'NameBasis\nbasis "ao basis" spherical\n  %s\nEND\nEndNameBasis\n'
        out = subprocess.run([sys.executable, str(REPO / 'tools/packs/build_pack.py'), str(PACK / 'pack.txt'), folder],
                             stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
        check(out.returncode == 0 and (work / 'Psi4-1.0.0.zip').exists(), 'the pack builds', out.stdout)
        out = subprocess.run([sys.executable, str(PACK / 'parsers/std2Psi4')], env=ENV, stdout=subprocess.PIPE,
                             stderr=subprocess.STDOUT, universal_newlines=True,
                             input=standard % 'O library "cc-pVDZ"\n  H library "cc-pVDZ"')
        check(out.stdout == DZ, 'a basis of the library is named', out.stdout)
        # A set for each element: each one Psi4 has is named, with its core
        # potential; the others are written out.
        sets = [('O library "aug-cc-pVDZ"\n  H library "cc-pVDZ"', '',
                 'basis {\nassign O aug-cc-pvdz\nassign H cc-pvdz\n}\n'),
                ('I library "def2-TZVP"\n  H library "def2-SVP"',
                 'NumericalBasis\nECP\n  I nelec 28\n  I ul\n  2 1.0 0.0\nEND\nEndNumericalBasis\n',
                 'basis {\nassign I def2-tzvp\nassign H def2-svp\n}\n'),
                ('O library "aug-cc-pVDZ"\n  H library "pcseg-1"',
                 'NumericalBasis\nbasis "ao basis" spherical print\nH S\n    3.4252509 0.15432897\n'
                 '    0.6239137 0.53532814\nEND\nEndNumericalBasis\n',
                 'basis {\nassign ecce\nassign O aug-cc-pvdz\n[ ecce ]\nspherical\n****\nH  0\nS   2  1.00\n'
                 '       3.42525090      0.15432897\n       0.62391370      0.53532814\n****\n}\n')]
        for names, numbers, want in sets:
            out = subprocess.run([sys.executable, str(PACK / 'parsers/std2Psi4')], env=ENV, stdout=subprocess.PIPE,
                                 stderr=subprocess.STDOUT, universal_newlines=True,
                                 input=numbers + standard % names)
            check(out.stdout == want, 'sets for each element: ' + names.split('\n')[0], out.stdout)

        for name in ('water_hf', 'water_b3lyp_opt', 'ammonia_mp2', 'hydroxyl_uhf'):
            text = (DATA / (name + '.psi4out')).read_text()
            (work / (name + '.psi4out')).write_text(text)
            done = subprocess.run([sys.executable, str(PACK / 'parsers/psi4.expt'), str(work / (name + '.psi4out'))])
            param = (work / (name + '.param')).read_text() if done.returncode == 0 else ''
            check('Theory:\t%s\n' % CASES[name][1] in param, 'import of ' + name, param)

    def near(got, want, tol=2e-5):
        return bool(got) and len(got[-1]) == len(want) and all(abs(a - b) < tol for a, b in zip(got[-1], want))

    hf = parse('water_hf')
    check(near(hf.get('TE'), [-76.0267511]), 'HF energy', hf)
    check(near(hf.get('DIPOLE'), [0, 0, -2.057714]) and near(hf.get('MULLIKEN'), [-0.30626, 0.15313, 0.15313]),
          'dipole moment and charges', hf)
    opt = parse('water_b3lyp_opt')
    check([len(opt.get(k, [])) for k in ('GEOMTRACE', 'TEVEC', 'EGRADVEC')] == [3, 3, 3],
          'one geometry, energy and gradient for each step', {k: len(v) for k, v in opt.items()})
    check(abs(opt['GEOMTRACE'][0][2] - 0.1173) < 1e-6 and near(opt['TEVEC'], opt['TE'][-1]), 'the steps are paired', opt)
    # The output of a run through Launch, gensub and psi4_job.py (#1052), whose GEOMTRACE was refused.
    launched = parse('water_hf_opt_launched')
    check([len(launched.get(k, [])) for k in ('GEOMTRACE', 'TEVEC', 'EGRADVEC')] == [3, 3, 3]
          and near(launched.get('TE'), [-75.9612828]), 'launched optimisation: a frame for each step', launched)
    text = (DATA / 'water_hf_opt_launched.psi4out').read_text()
    start = text.index('\t Z (Atomic Numbers)')
    out = subprocess.run([sys.executable, str(PACK / 'parsers/psi4.results')], universal_newlines=True,
                         input=text[start:text.index('\n\n', start) + 1], stdout=subprocess.PIPE).stdout
    check('size:\n1 3 3\nrowlabels:\nO H H\n' in out, 'a GEOMTRACE frame is one table of named atoms', out)
    oh = parse('hydroxyl_uhf')
    check(oh.get('SPINMOM') and abs(sum(oh['SPINMOM'][0]) - 1) < 1e-3, 'spin of OH', oh)
    mp2 = parse('ammonia_mp2')
    check(mp2.get('TE') and mp2['TE'][0][0] < -56.37, 'the MP2 energy, not the HF energy', mp2)
    sapt = parse('water_dimer_sapt0')
    want = {'SAPTELST': -36.9597, 'SAPTEXCH': 29.8402, 'SAPTIND': -8.8275, 'SAPTDISP': -5.3246, 'SAPTTOT': -21.2716}
    check(all(near(sapt.get(k), [v], 2e-3) for k, v in want.items()) and 'TE' not in sapt, 'SAPT terms, no monomer energy', sapt)
    argon = parse('argon_dimer_sapt0')
    check(argon['SAPTDISP'][0][0] < argon['SAPTELST'][0][0] < 0, 'argon is held by dispersion', argon)
    for name in ('wrong_input', 'unconverged', 'stopped'):
        check('TE' not in parse(name), 'no energy from ' + name)
        check('Psi4 exiting successfully' not in (DATA / (name + '.psi4out')).read_text(), name + ' does not end normally')
    freq_checks(near)
    cc_checks(near)
    td_checks(near)
    return check.finish()



def freq_checks(near):
    """Vibration and GeoVib (#1613): HF/def2-SVP water, Psi4 1.11."""
    freq = parse('water_hf_freq')
    units = freq.get('units', {})
    check(near(freq.get('VIBFREQ'), [0] * 6 + [1790.8183, 3972.4239, 4062.1162], 1e-3)
          and units.get('VIBFREQ') == 'cm-1', 'frequencies in cm-1, the 6 translations and rotations at 0', freq)
    check(near(freq.get('VIBIR'), [0] * 6 + [80.3978, 25.4594, 68.1178], 1e-3)
          and units.get('VIBIR') == 'KM/Mole', 'IR intensities in km/mol', freq)
    vib = (freq.get('VIB') or [[]])[-1]
    check(len(vib) == 9 * 3 * 3 and not any(vib[:6 * 9]) and vib[6 * 9 + 3:6 * 9 + 6] == [0.0, 0.43, 0.56],
          'a displacement vector for each atom of each of the 9 modes', vib)
    want = {'EZEROPT': 0.02238381, 'ETHERM': -75.93571030, 'ENTHALPY': -75.93476612,
            'ENTROPY': 298.15 * 0.07197125e-3, 'EGIBBS': -75.95622434}
    check(all(near(freq.get(k), [v], 1e-7) and units.get(k) == 'Hartree' for k, v in want.items()),
          'zero-point energy, E, H, T*S and G in hartree', freq)
    check(abs(want['ENTHALPY'] - want['ENTROPY'] - want['EGIBBS']) < 1e-7, 'G = H - TS')
    check(near(freq.get('THERMOTEMP'), [298.15]) and near(freq.get('THERMOPRES'), [1.0])
          and near(freq.get('THERMOSIGMA'), [2]) and units.get('THERMOPRES') == 'atm',
          '298.15 K, 1 atm, symmetry number 2', freq)
    geovib = parse('water_hf_geovib')
    check(near(geovib.get('VIBFREQ'), [0] * 6 + [1750.2738, 4148.4534, 4244.9466], 1e-3)
          and near(geovib.get('TE'), [-75.9612828]) and near(geovib.get('ENTHALPY'), [-75.93439540], 1e-7)
          and len(geovib.get('GEOMTRACE', [])) == 3, 'GeoVib: the steps, then frequencies and H at the end', geovib)
    # An imaginary frequency is printed as 1234.5678i: VIBFREQ holds it negative.
    text = (DATA / 'water_hf_freq.psi4out').read_text()
    block = text[text.index('  ==> Harmonic Vibrational'):text.index('  ==> Thermochemistry Components')]
    out = subprocess.run([sys.executable, str(PACK / 'parsers/psi4.results')], universal_newlines=True,
                         input=block.replace(' 1790.8183 ', ' 1790.8183i'), stdout=subprocess.PIPE).stdout
    check('-1790.8183' in out, 'an imaginary frequency is negative', out)
    with tempfile.TemporaryDirectory() as folder:
        for name, run in (('water_hf_freq', 'Vibration'), ('water_hf_geovib', 'GeoVib')):
            (Path(folder) / (name + '.psi4out')).write_text((DATA / (name + '.psi4out')).read_text())
            subprocess.run([sys.executable, str(PACK / 'parsers/psi4.expt'), str(Path(folder) / (name + '.psi4out'))])
            param = Path(folder) / (name + '.param')
            check(param.exists() and 'RunType:\t%s\n' % run in param.read_text(), 'import of ' + name + ' is ' + run)


def cc_checks(near):
    """CCSD and CCSD(T) energies (#1613): water and OH, cc-pVDZ, frozen core, Psi4 1.11."""
    for name, kind in (('water_ccsdt_conv', 'pk\ncc_type conv'), ('water_ccsdt_df', 'df\ncc_type df'),
                       ('water_ccsd_cd', 'cd\ncc_type cd'), ('hydroxyl_uccsdt', 'pk\ncc_type conv')):
        check('scf_type %s\n' % kind in (DATA / (name + '.psi4in')).read_text(),
              name + ': SCF and CC take one kind of integrals')
    parts = ('ESCF', 'EMP2', 'CORRELTN', 'ECCSD', 'ECCSDTCORR', 'ECCSDTPERT')
    want = {'water_ccsdt_conv': (-76.0267721, -76.2284380, -0.2112327, -76.2380047, -0.0030365, -76.2410412),
            'water_ccsdt_df': (-76.0267511, -76.2283873, -0.2113543, -76.2381055, -0.0030398, -76.2411452),
            'hydroxyl_uccsdt': (-75.3938389, -75.5428249, -0.1637029, -75.5575418, -0.0017305, -75.5592723)}
    for name, values in want.items():
        got = parse(name)
        units = got.get('units', {})
        check(all(near(got.get(k), [v], 2e-7) and units.get(k) == 'Hartree' for k, v in zip(parts, values)),
              name + ': SCF, MP2, CCSD correlation, CCSD, (T) and CCSD(T) energies in hartree', got)
        check(near(got.get('TE'), (got.get('ECCSDTPERT') or [[]])[-1], 1e-9),
              name + ': the total energy is CCSD(T)', got)
        if all(k in got for k in parts):
            check(near(got['ECCSD'], [got['ESCF'][-1][0] + got['CORRELTN'][-1][0]], 1e-8)
                  and near(got['ECCSDTPERT'], [got['ECCSD'][-1][0] + got['ECCSDTCORR'][-1][0]], 1e-8),
                  name + ': the parts add up', got)
    cd = parse('water_ccsd_cd')
    check(near(cd.get('ECCSD'), [-76.2379560], 2e-7) and near(cd.get('TE'), (cd.get('ECCSD') or [[]])[-1], 1e-9)
          and 'ECCSDTCORR' not in cd and 'ECCSDTPERT' not in cd, 'CCSD alone: no (T)', cd)
    with tempfile.TemporaryDirectory() as folder:
        for name, theory, integrals in (('water_ccsdt_df', 'RCCSD(T)', 'Density fitting'),
                                        ('water_ccsd_cd', 'RCCSD', 'Cholesky'),
                                        ('hydroxyl_uccsdt', 'UCCSD(T)', 'Conventional')):
            (Path(folder) / (name + '.psi4out')).write_text((DATA / (name + '.psi4out')).read_text())
            subprocess.run([sys.executable, str(PACK / 'parsers/psi4.expt'), str(Path(folder) / (name + '.psi4out'))])
            param = Path(folder) / (name + '.param')
            text = param.read_text() if param.exists() else ''
            check('Category:\tCC\nTheory:\t%s\n' % theory in text
                  and 'ES.Theory.CC.Integrals:\t%s\n' % integrals in text, 'import of ' + name, text)



def td_checks(near):
    """Excited states (#1613): tdscf_excitations, PBE0 or HF/def2-SVP, Psi4 1.11."""
    decks = {name: (DATA / (name + '.psi4in')).read_text() for name in CASES if 'td' in name}
    want = {'h2co_pbe0_tda': "states=5, triplets='none', tda=True", 'h2co_pbe0_tddft_st': "states=6, triplets='also', tda=False",
            'water_tdhf_triplets': "states=3, triplets='only', tda=False", 'hydroxyl_upbe0_tda': "states=4, triplets='none', tda=True",
            'water_pbe0_opt_td': "states=3, triplets='none', tda=True"}
    for name, args in want.items():
        check('tdscf_excitations(wfn, %s)\n' % args in decks[name] and 'symmetry c1\n' in decks[name],
              name + ': the states asked for, in C1', decks[name])
    check(re.search(r"optimize\('pbe0'\)\nE, wfn = energy\('pbe0'", decks['water_pbe0_opt_td']),
          'Geometry: the states at the optimised structure', decks['water_pbe0_opt_td'])
    with tempfile.TemporaryDirectory() as folder:
        work = Path(folder)
        # A choice left over from another run type or theory is not taken.
        for case in (('SCF', 'RHF', 'Vibration', 1, WATER, '', SVP, TD), ('MP2', 'RMP2', 'Energy', 1, WATER, '', SVP, TD)):
            rc, out, deck = generate(work, case)
            check(rc == 0 and 'tdscf' not in deck and 'symmetry' not in deck, 'no excited states for ' + case[2] + ' ' + case[1], deck)
        rc, out, deck = generate(work, ('DFT', 'RDFT', 'Energy', 1, WATER, '', SVP, dict(TD, **{'ES.Theory.DFT.XCFunctionals': 'TPSS'})))
        check(rc != 0 and 'meta-GGA' in out, 'TPSS excited states: says why not', out)
    tda = parse('h2co_pbe0_tda')
    units = tda.get('units', {})
    check(near(tda.get('EXCIENERGY'), [4.03486, 8.56402, 9.25808, 9.95245, 10.37533], 1e-6)
          and units.get('EXCIENERGY') == 'eV', 'H2CO TDA: the five lowest states in eV, n -> pi* first', tda)
    check(near(tda.get('EXCIOSC'), [0.0, 0.1666, 0.0019, 0.0007, 0.0], 1e-6), 'oscillator strengths', tda)
    # Psi4's squares add up to 1: lower case, so the panel does not double the weights.
    check((tda.get('EXCISYM') or [[]])[-1] == ['singlet'] * 5, 'five singlets', tda)
    trans = (tda.get('EXCITRANS') or [[]])[-1]
    check(len(trans) == 5 and trans[0] == '8>9:0.998596' and trans[3] == '5>11:-0.106550,7>9:0.593761,8>11:0.783896',
          'the transitions: MO numbers from 1, coefficients', trans)
    st = parse('h2co_pbe0_tddft_st')
    check(near(st.get('EXCIENERGY'), [3.16941, 4.00546, 5.25811, 7.74448, 8.53201, 9.16972], 1e-6)
          and (st.get('EXCISYM') or [[]])[-1] == ['triplet', 'singlet', 'triplet', 'triplet', 'singlet', 'singlet'],
          'full TD-DFT: three singlets and three triplets, in order of energy', st)
    check((st.get('EXCITRANS') or [[]])[-1][2:3] == ['7>9:1.017570'], 'the excitation, not the de-excitation', st)
    trip = parse('water_tdhf_triplets')
    check(near(trip.get('EXCIENERGY'), [8.28549, 10.22897, 10.34170], 1e-6)
          and (trip.get('EXCISYM') or [[]])[-1] == ['triplet'] * 3, 'TD-HF: triplets only', trip)
    oh = parse('hydroxyl_upbe0_tda')
    trans = (oh.get('EXCITRANS') or [[]])[-1]
    check(len(trans) == 4 and trans[0] == '4b>5b:0.998666' and trans[2] == '5a>6a:0.427810,4b>6b:-0.900029'
          and (oh.get('EXCISYM') or [[]])[-1] == ['-'] * 4, 'OH, unrestricted: alpha and beta orbitals, no spin name', oh)
    opt = parse('water_pbe0_opt_td')
    check(near(opt.get('EXCIENERGY'), [7.94890, 9.85677, 10.36686], 1e-6) and near(opt.get('TE'), [-76.2763475342], 1e-9)
          and len(opt.get('GEOMTRACE', [])) > 1, 'Geometry: the steps, then the states; the total energy is still read', opt)

    with tempfile.TemporaryDirectory() as folder:
        for name, spin, n, tda in (('h2co_pbe0_tddft_st', 'Singlets and triplets', '3', '0'),
                                   ('water_tdhf_triplets', 'Triplets', '3', '0'),
                                   ('water_pbe0_opt_td', 'Singlets', '3', '1')):
            (Path(folder) / (name + '.psi4out')).write_text((DATA / (name + '.psi4out')).read_text())
            subprocess.run([sys.executable, str(PACK / 'parsers/psi4.expt'), str(Path(folder) / (name + '.psi4out'))])
            param = Path(folder) / (name + '.param')
            text = param.read_text() if param.exists() else ''
            check('ES.Theory.TDDFT.Use:\t1\nES.Theory.TDDFT.NStates:\t%s\nES.Theory.TDDFT.Spin:\t%s\nES.Theory.TDDFT.TDA:\t%s\n'
                  % (n, spin, tda) in text, 'import of ' + name + ' keeps the excited states', text)


if __name__ == '__main__':
    sys.exit(main())
