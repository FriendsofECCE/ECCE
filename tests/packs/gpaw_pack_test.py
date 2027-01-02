#!/usr/bin/env python3
"""The GPAW pack (#1545): it builds and installs; ai.gpaw writes the inputs of
tests/packs/gpaw (--write renews them), whose logs are from GPAW 25.1 (`gpaw python
x.gpawpy > x.gpawout`, only the user, host, date, process number and clock times
replaced); gensub makes the job script; gpaw.desc and gpaw.results read the logs;
gpaw.expt imports them.  The values are compared with the numbers on the lines
GPAW prints them on.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from packs_lib import Checker, Sandbox, REPO         # noqa: E402

PACK = REPO / 'packs/GPAW'
DATA = REPO / 'tests/packs/gpaw'
ENV = dict(os.environ, PYTHONPATH=str(REPO / 'scripts/parsers'))
HARTREE = 27.211386245988
WATER = 'O 0.0 0.0 0.1173\nH 0.0 0.7572 -0.4692\nH 0.0 -0.7572 -0.4692\n'
OH = 'O 0.0 0.0 0.0\nH 0.0 0.0 0.97\n'
SI = 'Si 0.0 0.0 0.0\nSi 1.3575 1.3575 1.3575\n'
SI_PUSHED = 'Si 0.0 0.0 0.0\nSi 1.42 1.3575 1.3575\n'
CELL = [['0.0', '2.715', '2.715'], ['2.715', '0.0', '2.715'], ['2.715', '2.715', '0.0']]
# Two layers of a close-packed slab, 15 Angstrom of cell along z: the smallest thing SJM can run.
SLAB = 'Al 0.0 0.0 6.0\nAl 1.432 0.8267 8.338\n'
SLAB_CELL = [['2.864', '0.0', '0.0'], ['1.432', '2.4803', '0.0'], ['0.0', '0.0', '15.0']]
VACUUM = {'ES.Theory.GPAW.Vacuum': '3'}
SJM = {'ES.Theory.GPAW.SJM': '1', 'ES.Theory.GPAW.SJMPotential': '0.0', 'ES.Theory.GPAW.Kpoints': '2 2 1'}
# name: (theory, runtype, multiplicity, atoms, lattice or None, settings)
CASES = {
    'h2o_pw': ('PW', 'Energy', 1, WATER, None, dict(VACUUM, **{'ES.Theory.GPAW.Cutoff': '300'})),
    'h2o_lcao_opt': ('LCAO', 'Geometry', 1, WATER, None, VACUUM),
    'si_pw': ('PW', 'Energy', 1, SI, CELL, {'ES.Theory.GPAW.Cutoff': '300'}),
    'si_lcao_opt': ('LCAO', 'Geometry', 1, SI_PUSHED, CELL, {'ES.Runtype.GeomOpt.Iterations': '20'}),
    'o2_triplet_lcao': ('LCAO', 'Energy', 3, 'O 0.0 0.0 0.0\nO 0.0 0.0 1.21\n', None, VACUUM),
    'slab_sjm_lcao': ('LCAO', 'Energy', 1, SLAB, SLAB_CELL, SJM),
    'slab_sjm_fd': ('FD', 'Energy', 1, SLAB, SLAB_CELL, dict(SJM, **{'ES.Theory.GPAW.GridSpacing': '0.25'})),
    # Lawrencium has no PAW dataset: the way a user's input fails in GPAW itself.
    'wrong_input': ('LCAO', 'Energy', 1, 'Lr 0.0 0.0 0.0\nH 0.0 0.0 1.0\n', None, VACUUM),
}
# What the Theory Details dialog shows, in the order it shows it.
LABELS = ['Functional:', 'Plane-wave cutoff:', 'LCAO basis:',
          'dzp is double-zeta with polarisation, szp single-zeta with polarisation, sz single-zeta.',
          'Grid spacing:', "A smaller spacing is more accurate and slower; 0.2 is GPAW's default.",
          'k-points (a b c):', 'Smearing width, periodic cell:', 'Used only when the structure has a unit cell.',
          'Smearing width, molecule:', 'Vacuum around the molecule:',
          'The molecule is placed in a box with this much space on every side.', 'Max. Iterations:',
          ' Constant electrode potential', 'Potential vs SHE:', 'Absolute potential of SHE:', 'Solvent:',
          'Needs LCAO or FD and a periodic slab with vacuum above it. The potential is held by adding or removing '
          'electrons, with a counter charge in the solvent.',
          'Only the cavity of water is well tested in GPAW; the other solvents change the permittivity only.']
check = Checker()


def generate(work, case):
    theory, runtype, mult, atoms, lattice, more = case
    values = dict({'title': 'test', 'Charge': '0', 'Category': 'DFT', 'Theory': theory, 'RunType': runtype,
                   'ES.ChemSys.Multiplicity': str(mult)}, **more)
    (work / 'c.param').write_text(''.join('%s: %s\n' % v for v in values.items()))
    cell = 'lattice_vectors:\n' + ''.join(' '.join(row) + '\n' for row in lattice) if lattice else ''
    (work / 'c.frag').write_text('title: test\n%snum_atoms: %d\natom_info: symbol cart\natom_list:\n%s'
                                 % (cell, atoms.count('\n'), atoms))
    (work / 'c.in').write_text((PACK / 'parsers/gpaw.tpl').read_text())
    done = subprocess.run([sys.executable, str(PACK / 'parsers/ai.gpaw'), '-p', '-f', '-n', 'c', '-t', 'c.in'],
                          cwd=str(work), env=ENV, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
    return done.returncode, done.stdout, (work / 'c.in').read_text()


def parse(name):
    """{key: [values of each block]}, with gpaw.desc's own patterns (a line starts one block)."""
    lines = (DATA / (name + '.gpawout')).read_text().splitlines(True)
    entries = []
    for header, body in re.findall(r'^((?:\[\w+\])+)\n(.*?)^\[END\]', (PACK / 'parsers/gpaw.desc').read_text(), re.M | re.S):
        if header.startswith('[PROGRESS]'):
            continue
        spec = dict(re.findall(r'^(\w+)=(.*)$', body, re.M))
        entries.append((re.compile(spec['Begin']), spec))
    found = {}
    n = 0
    while n < len(lines):
        entry = next((e for e in entries if e[0].search(lines[n])), None)
        if entry is None:
            n += 1
            continue
        spec = entry[1]
        end = n + int(spec.get('Lines', 0))
        if 'End' in spec:
            end = n
            while end < len(lines) - 1 and not re.search(spec['End'], lines[end]):
                end += 1
            end = end + (0 if end == n else 1)
            end = max(end, n + 1)
        block = lines[n:end] if 'End' in spec else lines[n:n + int(spec['Lines'])]
        out = subprocess.run([sys.executable, str(PACK / 'parsers' / spec['Script'])], input=''.join(block),
                             stdout=subprocess.PIPE, universal_newlines=True, check=True).stdout
        for key, values, unit in re.findall(r'^key: (\w+)\n.*?^values:\n(.*?)\nunits:\n(\S+)\nEND', out, re.M | re.S):
            found.setdefault(key, []).append((unit, [float(v) for v in values.split()]))
        n = end
    return found


def printed(name, pattern):
    """The first number after the label of each line of the log that matches pattern."""
    return [float(re.search(r'(-?\d+\.\d+)', re.sub(pattern, '', line, count=1)).group(1))
            for line in (DATA / (name + '.gpawout')).read_text().splitlines() if re.search(pattern, line)]


def main():
    with tempfile.TemporaryDirectory() as folder:
        work = Path(folder)
        for name, case in CASES.items():
            rc, out, deck = generate(work, case)
            if '--write' in sys.argv:
                (DATA / (name + '.gpawpy')).write_text(deck)
            check(rc == 0 and deck == (DATA / (name + '.gpawpy')).read_text(), 'input of ' + name, out + deck)
        if '--write' in sys.argv:
            return 0

        # Mistakes the generator catches before a job is started.
        for what, case, text in (
                ('an odd number of electrons in a singlet', ('PW', 'Energy', 1, OH, None, {}), 'cannot have multiplicity'),
                ('a triplet of an odd number of electrons', ('PW', 'Energy', 3, OH, None, {}), 'cannot have multiplicity'),
                ('a functional it does not know', ('PW', 'Energy', 1, WATER, None, {'ES.Theory.GPAW.Functional': 'B3LYP'}),
                 'unknown functional'),
                ('a basis it does not know', ('LCAO', 'Energy', 1, WATER, None, {'ES.Theory.GPAW.Basis': 'tzp'}),
                 'unknown LCAO basis'),
                ('k-points that are not three numbers', ('PW', 'Energy', 1, SI, CELL, {'ES.Theory.GPAW.Kpoints': '2 2'}),
                 'three positive whole numbers'),
                ('an element it does not know', ('PW', 'Energy', 1, 'Q 0 0 0\n', None, {}), 'unknown element'),
                ('a theory it does not offer', ('NAO', 'Energy', 1, WATER, None, {}), 'unknown theory'),
                ('a grid spacing of zero', ('FD', 'Energy', 1, WATER, None, {'ES.Theory.GPAW.GridSpacing': '0'}),
                 'grid spacing must be above zero')):
            rc, out, deck = generate(work, case)
            check(rc != 0 and text in out, what + ' says why not', out)
        # Constant electrode potential: the SJM calculator, target = absolute SHE + potential.
        deck = generate(work, CASES['slab_sjm_lcao'])[2]
        check('SJM(' in deck and "'target_potential': 4.44" in deck and 'epsinf=78.36' in deck
              and 'SJMPower12Potential' in deck and 'pbc=[True, True, False]' in deck and "mode='lcao'" in deck and 'kpts=(2, 2, 1)' in deck,
              'the box on: SJM at 4.44 V, water', deck)
        check('SJM' not in generate(work, ('LCAO', 'Energy', 1, SLAB, SLAB_CELL, {}))[2], 'the box off: no SJM')
        # The dialog's default k-points (2 2 2), and none at all, on an SJM slab: no k-points along z.
        for kp in ({'ES.Theory.GPAW.Kpoints': '2 2 2'}, {}):
            more = dict({'ES.Theory.GPAW.SJM': '1', 'ES.Theory.GPAW.SJMPotential': '0.0'}, **kp)
            rc, out, deck = generate(work, ('LCAO', 'Energy', 1, SLAB, SLAB_CELL, more))
            check(rc == 0 and 'kpts=(2, 2, 1)' in deck, 'SJM slab with k-points %s: kpts=(2, 2, 1)' % (kp or 'unset'), out + deck)
        more = dict(SJM, **{'ES.Theory.GPAW.SJMPotential': '-0.5', 'ES.Theory.GPAW.SJMSolvent': 'Acetonitrile'})
        rc, out, deck = generate(work, ('LCAO', 'Energy', 1, SLAB, SLAB_CELL, more))
        check(rc == 0 and "'target_potential': 3.94" in deck and 'epsinf=35.94' in deck, 'potential and solvent reach the script', out + deck)
        more = dict(SJM, **{'ES.Theory.GPAW.SJMSolvent': 'Propylene carbonate', 'ES.Theory.GPAW.SJMSHE': '4.5'})
        rc, out, deck = generate(work, ('LCAO', 'Geometry', 1, SLAB, SLAB_CELL, more))
        check(rc == 0 and "'target_potential': 4.5" in deck and 'epsinf=64.92' in deck and 'BFGS(' in deck,
              'the stored SHE value is used; Geometry works too', out + deck)
        # FD: a real-space grid, GPAW's default spacing 0.2 Angstrom; it takes SJM as LCAO does.
        rc, out, deck = generate(work, ('FD', 'Energy', 1, WATER, None, VACUUM))
        check(rc == 0 and "mode='fd',\n  h=0.2," in deck and 'basis=' not in deck and 'PW(' not in deck, 'FD with the default spacing', out + deck)
        rc, out, deck = generate(work, ('FD', 'Geometry', 1, SI, CELL, {'ES.Theory.GPAW.GridSpacing': '0.18'}))
        check(rc == 0 and "mode='fd',\n  h=0.18," in deck and 'BFGS(' in deck and 'pbc=True' in deck, 'FD Geometry of a cell, spacing set', out + deck)
        deck = generate(work, CASES['slab_sjm_fd'])[2]
        check('SJM(' in deck and "mode='fd',\n  h=0.25," in deck and 'pbc=[True, True, False]' in deck, 'SJM with FD', deck)
        for what, case, text in (
                ('plane waves', ('PW', 'Energy', 1, SLAB, SLAB_CELL, SJM), 'real-space theory, LCAO or FD'),
                ('a molecule', ('LCAO', 'Energy', 1, WATER, None, dict(SJM, **VACUUM)), 'unit cell'),
                ('a solvent it does not know', ('LCAO', 'Energy', 1, SLAB, SLAB_CELL, dict(SJM, **{'ES.Theory.GPAW.SJMSolvent': 'Hexane'})),
                 'unknown solvent')):
            rc, out, deck = generate(work, case)
            check(rc != 0 and text in out, 'a constant potential with ' + what + ' says why not', out)

        # A cell takes any electron count: smearing fills the levels.
        rc, out, deck = generate(work, ('PW', 'Energy', 1, 'Al 0.0 0.0 0.0\n', CELL, {}))
        check(rc == 0 and 'pbc=True' in deck and 'FermiDirac(0.1)' in deck and 'center' not in deck,
              'a cell of an odd number of electrons is accepted, with the width of a cell', out + deck)
        rc, out, deck = generate(work, ('LCAO', 'Energy', 3, WATER, None, {}))
        check(rc != 0 or 'fixmagmom=True' in deck, 'a molecule keeps its moment fixed', out + deck)
        rc, out, deck = generate(work, ('LCAO', 'Energy', 1, WATER, None, dict(VACUUM, **{
            'ES.Theory.GPAW.Functional': 'RPBE', 'ES.Theory.GPAW.Basis': 'szp', 'ES.Theory.GPAW.Iterations': '50'})))
        check(rc == 0 and "xc='RPBE'" in deck and "basis='szp'" in deck and "'maximum iterations': 50" in deck
              and 'spinpol' not in deck, 'the settings reach the script', out + deck)

        out = subprocess.run([sys.executable, str(REPO / 'tools/packs/build_pack.py'), str(PACK / 'pack.txt'), folder],
                             stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
        check(out.returncode == 0 and list(work.glob('GPAW-*.zip')), 'the pack builds', out.stdout)

        for name, theory, runtype, count in (('h2o_pw', 'PW', 'Energy', 3), ('h2o_lcao_opt', 'LCAO', 'Geometry', 3),
                                             ('si_pw', 'PW', 'Energy', 2), ('si_lcao_opt', 'LCAO', 'Geometry', 2),
                                             ('o2_triplet_lcao', 'LCAO', 'Energy', 2)):
            (work / (name + '.gpawout')).write_text((DATA / (name + '.gpawout')).read_text())
            done = subprocess.run([sys.executable, str(PACK / 'parsers/gpaw.expt'), str(work / (name + '.gpawout'))])
            param = (work / (name + '.param')).read_text() if done.returncode == 0 else ''
            frag = (work / (name + '.frag')).read_text() if done.returncode == 0 else ''
            check('Theory:\t%s\n' % theory in param and 'RunType:\t%s\n' % runtype in param
                  and 'num_atoms:\t%d\n' % count in frag, 'import of ' + name, param + frag)
        param = (work / 'h2o_pw.param').read_text()
        check('ES.Theory.GPAW.Cutoff:\t300.0\n' in param and 'ES.Theory.GPAW.Functional:\tPBE\n' in param
              and 'ES.Theory.GPAW.SmearingMolecule:\t0.01\n' in param and 'ES.Theory.GPAW.Kpoints' not in param,
              'import of the plane-wave settings', param)
        param = (work / 'h2o_lcao_opt.param').read_text()
        check('ES.Theory.GPAW.Basis:\tdzp\n' in param, 'import of the basis', param)
        param = (work / 'si_pw.param').read_text()
        frag = (work / 'si_pw.frag').read_text()
        check('ES.Theory.GPAW.Kpoints:\t2 2 2\n' in param and 'ES.Theory.GPAW.SmearingCell:\t0.1\n' in param
              and 'lattice_vectors:\n0.000000 2.715000 2.715000\n2.715000 0.000000 2.715000\n' in frag,
              'import of the k-points and the cell', param + frag)
        check('ES.ChemSys.Multiplicity:\t3\n' in (work / 'o2_triplet_lcao.param').read_text(), 'import of the multiplicity')
        frag = (work / 'o2_triplet_lcao.frag').read_text()
        check(' O 3.000000 3.000000 3.000000\n O 3.000000 3.000000 4.210000\n' in frag, 'import of the geometry', frag)
        (work / 'fd.gpawout').write_text((DATA / 'h2o_pw.gpawout').read_text().replace('mode: {ecut: 300.0,\n         name: pw}',
                                                                                     'gpts: [24, 24, 24]'))
        done = subprocess.run([sys.executable, str(PACK / 'parsers/gpaw.expt'), str(work / 'fd.gpawout')],
                              stdout=subprocess.PIPE, universal_newlines=True)
        param = (work / 'fd.param').read_text() if done.returncode == 0 else ''
        check('Theory:\tFD\n' in param and 'GridSpacing' not in param, 'a finite-difference log is imported as FD', done.stdout + param)
        (work / 'slab_sjm_fd.gpawout').write_text((DATA / 'slab_sjm_fd.gpawout').read_text())
        done = subprocess.run([sys.executable, str(PACK / 'parsers/gpaw.expt'), str(work / 'slab_sjm_fd.gpawout')],
                              stdout=subprocess.PIPE, universal_newlines=True)
        param = (work / 'slab_sjm_fd.param').read_text() if done.returncode == 0 else ''
        check('Theory:\tFD\n' in param and 'ES.Theory.GPAW.GridSpacing:\t0.25\n' in param and 'Kpoints:\t2 2 1\n' in param,
              'import of an FD slab: theory, spacing, k-points', done.stdout + param)

    def near(got, want, tol=1e-7):
        return bool(got) and len(got[-1][1]) == len(want) and all(abs(a - b) < tol for a, b in zip(got[-1][1], want))

    def total(name, count=None):
        """The total energy the log gives: its reference plus the last Extrapolated line, in hartree."""
        ref = printed(name, r'Energy contributions relative to reference atoms: \(reference =')
        extrapolated = printed(name, r'^Extrapolated:')
        return [(r + e) / HARTREE for r, e in zip(ref, extrapolated)]

    # H2O in a box, plane waves.
    pw = parse('h2o_pw')
    check(near(pw.get('TE'), [total('h2o_pw')[-1]]) and -76.4 < pw["TE"][-1][1][0] < -76.0 and pw['TE'][-1][0] == 'Hartree',
          'total energy in hartree', pw.get('TE'))
    check(near(pw.get('EFERMI'), printed('h2o_pw', r'^Fermi level:')) and pw['EFERMI'][-1][0] == 'eV', 'Fermi level', pw.get('EFERMI'))
    grad = pw['EGRADVEC'][-1]
    check(len(grad[1]) == 9 and grad[0] == 'Hartree/Bohr' and abs(grad[1][2] - -2.53861 * 0.529177210903 / HARTREE) < 1e-8
          and abs(grad[1][5] - 1.13008 * 0.529177210903 / HARTREE) < 1e-8, 'forces are gradients in hartree/bohr', grad)
    check(len(pw['GEOMTRACE']) == 1 and len(pw['TEVEC']) == 1 and 'MAGMOM' not in pw, 'one frame, no moment', pw)
    check(pw['GEOMTRACE'][0][1][:6] == [3.0, 3.7572, 3.5865, 3.0, 4.5144, 3.0] and pw['GEOMTRACE'][0][0] == 'Angstrom',
          'the geometry is in Angstrom', pw['GEOMTRACE'])

    # Bulk silicon, plane waves, 2 x 2 x 2 k-points.
    si = parse('si_pw')
    check(near(si.get('TE'), [total('si_pw')[-1]]) and near(si.get('EFERMI'), [5.70191]), 'cell: energy and Fermi level', si)
    check(all(abs(v) < 1e-9 for v in si['EGRADVEC'][-1][1]) and len(si['EGRADVEC'][-1][1]) == 6,
          'the forces of the perfect crystal are zero', si['EGRADVEC'])

    # Optimisations: a frame and an energy for each geometry, those of the last one in TE.
    for name, atoms, steps in (('h2o_lcao_opt', 3, 3), ('si_lcao_opt', 2, 3)):
        opt = parse(name)
        energies = total(name)
        check(len(opt['GEOMTRACE']) == steps and len(opt['TEVEC']) == steps
              and all(len(frame[1]) == 3 * atoms for frame in opt['GEOMTRACE']), name + ': a frame for each step', {k: len(v) for k, v in opt.items()})
        check(all(abs(a[1][0] - b) < 1e-9 for a, b in zip(opt['TEVEC'], energies)) and abs(opt['TE'][-1][1][0] - energies[-1]) < 1e-9,
              name + ': the energy of each frame', opt['TEVEC'])
        check(opt['TEVEC'][0][1][0] > opt['TEVEC'][-1][1][0], name + ': the energy falls', opt['TEVEC'])
        check(opt['GEOMTRACE'][0][1] != opt['GEOMTRACE'][-1][1], name + ': the geometry moves')
        text = (DATA / (name + '.gpawout')).read_text()
        check('Optimizer converged' in text, name + ' converged')
        check(abs(opt['EGRADVEC'][-1][1][2]) < 0.05 * 0.529177210903 / HARTREE * 3, name + ': the last forces are small',
              opt['EGRADVEC'][-1])
    # The step that is printed as the last is the one whose forces are below fmax.
    check(abs(parse('h2o_lcao_opt')['TEVEC'][-1][1][0] * HARTREE - (-2065.832626 - 12.989608)) < 1e-4,
          'the optimised water energy is reference plus -12.989608 eV')

    # A triplet: the moment is read, the first Fermi level is spin up.
    o2 = parse('o2_triplet_lcao')
    check(near(o2.get('MAGMOM'), [2.000052]) and o2['MAGMOM'][-1][0] == 'muB', 'magnetic moment', o2.get('MAGMOM'))
    check(near(o2.get('EFERMI'), [-0.43546]), 'the first of two Fermi levels', o2.get('EFERMI'))
    check(near(o2.get('TE'), [total('o2_triplet_lcao')[-1]]) and -150.4 < o2['TE'][-1][1][0] < -149.9, 'O2 energy', o2.get('TE'))

    # SJM: the grand potential is the total energy, the canonical one is kept; the values of the last attempt.
    for name in ('slab_sjm_lcao', 'slab_sjm_fd'):
        if not (DATA / (name + '.gpawout')).exists():
            continue
        sjm = parse(name)
        ref = printed(name, r'Energy contributions relative to reference atoms: \(reference =')[-1]
        grand = printed(name, r'^ \(Grand\) extrapolated:')[-1]
        check(near(sjm.get('TE'), [(ref + grand) / HARTREE]) and sjm['TE'][-1][0] == 'Hartree', name + ': TE is the grand potential', sjm.get('TE'))
        check(near(sjm.get('ECANON'), [(ref + printed(name, r'^Extrapolated:')[-1]) / HARTREE]), name + ': the canonical energy', sjm.get('ECANON'))
        check(near(sjm.get('SJMEXCESS'), printed(name, r'^ N \(excess electrons\):')[-1:]) and sjm['SJMEXCESS'][-1][0] == 'e',
              name + ': excess electrons', sjm.get('SJMEXCESS'))
        check(near(sjm.get('SJMPOT'), printed(name, r'^ mu \(workfunction, eV\):')[-1:]) and sjm['SJMPOT'][-1][0] == 'V'
              and abs(sjm['SJMPOT'][-1][1][0] - 4.44) <= 0.01, name + ': the potential reached, 4.44 +/- 0.01 V', sjm.get('SJMPOT'))
        check('TEVEC' not in sjm and len(sjm.get('GEOMTRACE', [])) == 1 and near(sjm.get('EFERMI'), printed(name, r'^Fermi level:')[-1:]),
              name + ': no energy per attempt, one frame, the Fermi level', {k: len(v) for k, v in sjm.items()})
    check(near(parse('slab_sjm_lcao').get('SJMEXCESS'), [-0.058796]), 'the excess electrons of the LCAO fixture')
    check(all(k not in parse(n) for n in ('h2o_pw', 'si_lcao_opt') for k in ('ECANON', 'SJMEXCESS', 'SJMPOT')), 'no SJM values without SJM')

    # The progress lines of the desc against the lines of the logs.
    progress = re.findall(r'^\[PROGRESS\]\nBegin=(.*)$', (PACK / 'parsers/gpaw.desc').read_text(), re.M)
    text = (DATA / 'h2o_lcao_opt.gpawout').read_text()
    counts = [sum(1 for line in text.splitlines() if re.search(p, line)) for p in progress]
    check(counts[0] >= 20 and counts[1] == 3 and counts[2] == 3 and counts[3] == 1 and counts[4] == 0,
          'progress lines of an optimisation', counts)
    step = re.search(progress[2], text, re.M)
    check(step and step.groups() == ('0', '-12.953635', '1.718991'), 'the optimiser step', step and step.groups())

    # The dialog says in plain words what each number is.
    shown = re.findall(r'^\s*(?:int|float|combo|check|text|note)\s.*?label="([^"]*)"',
                       (PACK / 'codereg/gpawtheory.dlg').read_text(), re.M)
    check(shown == LABELS, 'Theory Details labels', '\n'.join(shown))

    # A log that does not end with the script's last line is a failure.
    marker = re.search(r"NORMAL_END = '(.*)'", (PACK / 'parsers/gpaw_job.py').read_text()).group(1)
    for name in CASES:
        if not (DATA / (name + '.gpawout')).exists():
            continue
        ended = re.search(marker, (DATA / (name + '.gpawout')).read_text(), re.M) is not None
        check(ended == (name != 'wrong_input'), name + (' ends' if name != 'wrong_input' else ' does not end') + ' normally')
    check('TE' not in parse('wrong_input'), 'no energy from wrong_input')
    check('FileNotFoundError' in (DATA / 'wrong_input.gpawout').read_text(), 'the failure is GPAW\'s own')

    job_script()
    return check.finish()


def job_script():
    """gensub writes the line that runs GPAW, for one process and for several."""
    sb = Sandbox()
    work = sb.root / 'work'
    work.mkdir()
    env = sb.env(PYTHONPATH=str(REPO / 'scripts/parsers'))
    out = subprocess.run([sys.executable, str(REPO / 'tools/packs/build_pack.py'), str(PACK / 'pack.txt'), str(sb.root / 'zip')],
                         stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
    built = sb.root / 'zip/GPAW-0.1.0.zip'
    rc, obj, text = sb.run('install', str(built))
    if not check(out.returncode == 0 and rc == 0, 'the pack installs', out.stdout + text):
        return
    home = sb.root / 'ecce'
    (home / 'siteconfig').mkdir(parents=True)
    shutil.copytree(str(REPO / 'scripts'), str(home / 'scripts'))
    (home / 'siteconfig/submit.site').write_text('')
    (home / 'siteconfig/Machines').write_text('box\tbox\tGeneric\tLocal\tUnspecified\t64:1\tssh\t:GPAW\tWS\n')
    (sb.home / '.ECCE').mkdir(exist_ok=True)
    (sb.home / '.ECCE/CONFIG.box').write_text('GPAW: /usr/bin/gpaw\n')
    genv = dict(env, ECCE_HOME=str(home))
    for procs, want in (('1', '"$gpaw" python gpaw.gpawpy > gpaw.gpawout 2>&1\n'),
                        ('4', '"$gpaw" -P 4 python gpaw.gpawpy > gpaw.gpawout 2>&1\n')):
        done = subprocess.run([sys.executable, str(home / 'scripts/gensub'), '-H', 'box', '-Q', 'Shell', '-c', 'GPAW',
                               '-r', str(work), '-i', 'gpaw.gpawpy', '-o', 'gpaw.gpawout', '-f', 'submit__gpaw',
                               '-n', procs], cwd=str(work), env=genv, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                              universal_newlines=True, timeout=120)
        script = (work / 'submit__gpaw').read_text() if (work / 'submit__gpaw').exists() else ''
        check(done.returncode == 0 and want in script and 'gpaw=/usr/bin/gpaw\n' in script and 'ECCE_GPAW' in script,
              'the job script runs GPAW with %s process(es)' % procs, done.stdout + script)
    shutil.rmtree(str(sb.root))


if __name__ == '__main__':
    sys.exit(main())
