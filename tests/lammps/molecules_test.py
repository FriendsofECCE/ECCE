#!/usr/bin/env python3
"""One force field description, two programs: every energy term (#1482).

    tests/lammps/molecules_test.py [--update]

Reads the processed GROMACS topologies in fixtures/molecules, writes the LAMMPS
files and compares the terms of one configuration with GROMACS' numbers, stored
in references.json; with gmx here, also those with GROMACS now.  Without lmp
only the reader and the refusals are tested.

--update makes the fixtures again from ECCE's examples and GROMACS' own files
(needs gmx): water, SPC/E in the box of spc216.gro; decane, OPLS-AA, 20 of the
example's molecules; trpcage, the example's protein (AMBER99SB-ILDN) with its
ions and 300 of its waters; tryptophan, the zwitterion in CHARMM27;
peptide, residues 10 to 20 of the same protein in CHARMM27 with TIP3P water;
tip4p, 216 waters in CHARMM27.  Other four-site waters are put into the fixtures
here.  terms.top, which has the functions those do not, is written by hand.
"""
import argparse
import json
import math
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from systems import PARSERS, REPO, Checker, thermo    # noqa: E402
sys.path.insert(0, str(PARSERS))
from lammps_molecules import LammpsForceField, read_gro    # noqa: E402
from md_forcefield import KJ_PER_KCAL, ForceFieldError, Settings, read_gromacs, read_mdp    # noqa: E402

check = Checker()
FIXTURES = HERE / 'fixtures/molecules'
EXAMPLES = REPO / 'data/client/examples'
CUTOFF = 0.9
# System -> what its run differs in.
SWITCH, SHIFT = {'vdw-modifier': 'Force-switch', 'rvdw-switch': 0.7}, {'vdw-modifier': 'Potential-shift'}
SYSTEMS = {'water': {}, 'decane': {'DispCorr': 'Ener'}, 'trpcage': {'constraints': 'h-bonds'}, 'tryptophan': {}, 'terms': {},
           'tip4p': {'DispCorr': 'Ener'}, 'tip4p; OPC': {}, 'tip4p; TIP4P/2005, force switch': SWITCH,
           'trpcage; TIP4P-Ew': {'constraints': 'h-bonds'}, 'peptide; TIP4P-Ew': {'constraints': 'h-bonds'}, 'peptide': {'DispCorr': 'Ener', 'constraints': 'h-bonds'},
           # "fixture; its water, what is done otherwise"
           'peptide, force switch': SWITCH, 'peptide, shift': SHIFT, 'water, force switch': SWITCH, 'water, shift': SHIFT,
           'peptide, potential switch': dict(SWITCH, **{'vdw-modifier': 'Potential-switch'})}
# Four-site water -> sigma, epsilon, the charge of H, O-H, H-H, a of the site.
WATERS = {'OPC': (0.3166552, 0.8903586, 0.6791, 0.08724, 0.13712, 0.147803),
          'TIP4P/2005': (0.31589, 0.7749, 0.5564, 0.09572, 0.15139, 0.13193828),
          'TIP4P-Ew': (0.316435, 0.680946, 0.52422, 0.09572, 0.15139, 0.106676721)}
FORCES = ('water', 'trpcage', 'peptide', 'tip4p')     # the fixtures whose forces are compared as well
# Term -> its names in GROMACS, its columns in LAMMPS' (thermo_style).
TERMS = {
    'bond': (['Bond'], ['E_bond']),
    'angle': (['Angle', 'U-B', 'G96Angle', 'Restr. Angles'], ['E_angle']),
    'dihedral': (['Proper Dih.', 'Ryckaert-Bell.', 'Fourier Dih.'], ['E_dihed']),
    'improper': (['Per. Imp. Dih.', 'Improper Dih.'], ['E_impro']),
    'cmap': (['CMAP Dih.'], ['f_cmap']),
    'LJ': (['LJ-14', 'LJ (SR)'], ['E_vdwl']),
    'Coulomb': (['Coulomb-14', 'Coulomb (SR)', 'Coul. recip.'], ['E_coul', 'E_long']),
    'tail': (['Disper. corr.'], ['E_tail']),
}


def mdp(**more):
    """Plain cutoffs and a tight Ewald sum: what both programs do alike."""
    values = {'integrator': 'md', 'nsteps': 0, 'continuation': 'yes', 'cutoff-scheme': 'Verlet',
              'verlet-buffer-tolerance': -1, 'rlist': CUTOFF, 'vdwtype': 'Cut-off', 'vdw-modifier': 'None',
              'rvdw': CUTOFF, 'coulombtype': 'PME', 'coulomb-modifier': 'None', 'rcoulomb': CUTOFF,
              'ewald-rtol': 1e-6, 'fourierspacing': 0.08, 'pme-order': 8, 'nstenergy': 1, 'nstfout': 1}
    values.update(more)
    return ''.join('%s = %s\n' % item for item in values.items())


def command(argv, folder, said='', out=None):
    env = dict(os.environ, GMX_MAXBACKUP='-1', OMP_NUM_THREADS='1')
    done = subprocess.run(argv, cwd=str(folder), env=env, input=said, stdout=subprocess.PIPE,
                          stderr=subprocess.DEVNULL if out else subprocess.STDOUT, universal_newlines=True, timeout=600)
    if done.returncode:
        raise RuntimeError('%s: %s' % (' '.join(argv[:2]), done.stdout[-1500:]))
    if out:
        (folder / out).write_text(done.stdout)


def files(name, folder):
    """The topology and the structure of a system."""
    fixture, _, water = name.split(',')[0].partition('; ')
    top, gro = FIXTURES / (fixture + '.top'), FIXTURES / (fixture + '.gro')
    text = top.read_text()
    if water:
        text, a = foursite(text, *WATERS[water]), WATERS[water][-1]
    elif 'virtual_sites3' in text:
        a = float(text.split('[ virtual_sites3 ]')[1].split()[6])
    else:
        return top, gro
    (folder / 'four.top').write_text(text)
    return folder / 'four.top', exact(gro, folder / 'four.gro', a)


def exact(gro, out, a):
    """OUT: GRO with the fourth site of its waters at a (OH1 + OH2).  GROMACS uses
    it at step 0 as it stands in the file, and three decimals there are 33
    kJ/mol for 216 waters."""
    rows = gro.read_text().splitlines()
    positions, _, cell = read_gro(gro)
    atoms = []
    for row, x in zip(rows[2:-1], positions):
        name = row[10:15].strip()
        if row[5:10].strip() == 'SOL' and name[0] == 'M':
            continue
        atoms.append((row[:15], x))
        if name == 'HW2':
            o, h1, h2 = (r[1] for r in atoms[-3:])
            near = [[u - v for u, v in zip(h, o)] for h in (h1, h2)]
            for d in near:
                for k in (2, 1, 0):         # the nearest image, along c, b, a
                    n = round(d[k] / cell[k][k])
                    d[:] = [u - n * v for u, v in zip(d, cell[k])]
            atoms.append((row[:10] + '   MW', [u + a * (v + w) for u, v, w in zip(o, *near)]))
    lines = [rows[0], '%5d' % len(atoms)] + ['%s%5d%s' % (head, (i + 1) % 100000, ''.join('%12.7f' % (u / 10) for u in x))
                                             for i, (head, x) in enumerate(atoms)] + [rows[-1]]
    out.write_text('\n'.join(lines) + '\n')
    return out


def foursite(text, sigma, epsilon, charge, oh, hh, a):
    """TEXT, a processed topology, with this water in place of its own."""
    text = re.sub(r'\[ moleculetype \]\nSOL.*?(?=\[ moleculetype \]|\[ system \])', """[ moleculetype ]
SOL 2
[ atoms ]
1 OW4 1 SOL OW 1 0 15.9994
2 HW4 1 SOL HW1 1 %g 1.008
3 HW4 1 SOL HW2 1 %g 1.008
4 MW4 1 SOL MW 1 %g 0
[ settles ]
1 1 %g %g
[ virtual_sites3 ]
4 1 2 3 1 %.9g %.9g
[ exclusions ]
1 2 3 4
2 3 4
3 4
""" % (charge, charge, -2 * charge, oh, hh, a, a), text, flags=re.S)
    at = text.index('[ atomtypes ]')
    return text[:at] + '[ atomtypes ]\nOW4 8 15.9994 0 A %g %g\nHW4 1 1.008 0 A 0 0\nMW4 0 0 0 D 0 0\n' % (sigma, epsilon) + text[at:]


def gromacs(gmx, folder, top, gro, settings):
    """GROMACS' terms in kJ/mol."""
    (folder / 'x.mdp').write_text(settings)
    command([gmx, 'grompp', '-f', 'x.mdp', '-c', str(gro), '-p', str(top), '-o', 'x.tpr', '-maxwarn', '5'], folder)
    command([gmx, 'mdrun', '-s', 'x.tpr', '-deffnm', 'x', '-ntmpi', '1', '-ntomp', '1', '-nb', 'cpu'], folder)
    # The log has six digits, too few for the Coulomb terms.
    command([gmx, 'energy', '-f', 'x.edr', '-o', 'x.xvg', '-dp'], folder, ' '.join(map(str, range(1, 40))) + '\n0\n')
    rows = (folder / 'x.xvg').read_text().splitlines()
    names = [re.search('"(.*)"', r).group(1) for r in rows if re.match(r'@ s\d+ legend', r)]
    found = dict(zip(names, map(float, rows[-1].split()[1:])))
    command([gmx, 'dump', '-f', 'x.trr'], folder, out='forces')
    rows = re.findall(r' f\[ *\d+\]=\{([^}]*)\}', (folder / 'forces').read_text())
    return ({term: sum(found.get(n, 0.0) for n in names) for term, (names, _) in TERMS.items()},
            [[float(w) for w in row.split(',')] for row in rows])


def lammps(lmp, folder, field, gro):
    """LAMMPS' terms in kJ/mol."""
    positions, velocities, cell = read_gro(gro)
    (folder / 'lammps.data').write_text(field.data(positions, cell, velocities))
    (folder / 'lammps.cmap').write_text(field.cmap())
    maps = ' f_cmap' if field.maps else ''
    (folder / 'x.lmpin').write_text(field.input() + 'thermo_style custom step ebond eangle edihed eimp evdwl ecoul elong etail' + maps + '\n'
                                    'thermo_modify format float %.8f\nrun 0\n')
    with open(str(folder / 'x.lmpin'), 'a') as deck:        # and the forces, without those of the constraints
        # Again from the file: fix shake has moved the atoms onto its lengths.
        deck.write('clear\n' + field.input())
        if field.shake_bonds:
            deck.write('unfix constraints\n')
        for kind, held in (('bond', field.shake_bonds), ('angle', field.shake_angles)):
            types = field.kinds[kind]
            for line in types.lines():
                n, *rest = line.split('#')[0].split()
                if int(n) in held:
                    style = [rest.pop(0)] if len(types.styles()) > 1 else []
                    deck.write(' '.join(['%s_coeff' % kind, n] + style + ['0'] + rest[1:]) + '\n')
        deck.write('run 0\nwrite_dump all custom x.forces fx fy fz modify sort id format float %.10g\n')
    command([lmp, '-in', 'x.lmpin', '-log', 'x.log', '-screen', 'none'], folder)
    row = thermo((folder / 'x.log').read_text())[0]
    found = {term: sum(row.get(c, 0.0) for c in columns) * KJ_PER_KCAL for term, (_, columns) in TERMS.items()}
    found['LJ'] -= found['tail']        # E_vdwl includes it
    rows = (folder / 'x.forces').read_text().split('fx fy fz', 1)[1].splitlines()[1:]
    return found, [[float(w) * KJ_PER_KCAL * 10 for w in row.split()] for row in rows]


def forces(name, field, want, got):
    want = field.kept(want)
    size = math.sqrt(sum(f * f for row in want for f in row) / len(want))
    apart = [math.dist(a, b) for a, b in zip(want, got)]
    rms = math.sqrt(sum(d * d for d in apart) / len(apart))
    print('      force per atom %.0f, difference %.3f, largest %.3f kJ/mol/nm' % (size, rms, max(apart)))
    check(len(want) == len(got) and rms < 2e-4 * size, '%s: every force as in GROMACS' % name, (rms, size))


def compare(name, field, want, got):
    """The 1/(4 pi eps0) of both agree to 1e-8, GROMACS computes in single
    precision: 1e-4 of a term, 0.01 kJ/mol for a small one."""
    print('      %-10s %14s %14s %10s' % (name, 'GROMACS', 'LAMMPS', 'kJ/mol'))
    for term in TERMS:
        if want[term] or got[term]:
            print('      %-10s %14.4f %14.4f %10.4f' % (term, want[term], got[term], got[term] - want[term]))
    # GROMACS has one mean C6 for all pairs and leaves out the r^-12 part.
    loose = {'tail': 0.02}
    off = [t for t in TERMS if abs(want[t] - got[t]) > max(0.01, loose.get(t, 1e-4) * abs(want[t]))]
    check(not off, '%s: every term as in GROMACS' % name, off)


# -- fixtures ----------------------------------------------------------------
def prune(text):
    """A processed topology without the parameters of types it does not use."""
    rows, section = [], ''
    for raw in text.replace('\\\n', ' ').splitlines():
        line = raw.split(';')[0].strip()
        if line.startswith('['):
            section = line.strip('[] ')
        if line and section and not line.startswith('*'):
            rows.append((section, line))
    used = {line.split()[1] for s, line in rows if s == 'atoms' and not line.startswith('[')}
    bonded = set(used)
    for s, line in rows:
        w = line.split()
        if s == 'atomtypes' and w[0] in used:
            bonded.add(w[1])
    out = []
    for s, line in rows:
        w = line.split()
        n = {'atomtypes': 1, 'bondtypes': 2, 'constrainttypes': 2, 'pairtypes': 2, 'nonbond_params': 2, 'angletypes': 3,
             'dihedraltypes': 4, 'cmaptypes': 5, 'implicit_genborn_params': 1}.get(s, 0)
        if line.startswith('[') or (s != 'implicit_genborn_params' and set(w[:n]) <= bonded | {'X'}):
            # GROMACS reads lines of 4095 characters.
            out.append(line if s != 'cmaptypes' or line.startswith('[') else
                       '\\\n'.join(' '.join(w[i:i + 8]) for i in range(0, len(w), 8)))
    return '\n'.join(out) + '\n'


def update(gmx, folder):
    share = Path('/usr/share/gromacs/top')
    phases = EXAMPLES / 'genchem/gases-liquids-solids'
    cage = EXAMPLES / 'computational/gromacs/gromacs-trpcage'

    def keep(name, top, title, atoms, box, wanted, include=()):
        """The atoms of a .gro file and the processed topology for them."""
        gro = FIXTURES / (name + '.gro')
        gro.write_text('\n'.join([title, '%5d' % len(atoms)] + [a[:44] for a in atoms] + [box]) + '\n')
        text = Path(str(top)).read_text()
        text = re.sub(r'(?s)(\[ molecules \]\n).*', lambda m: m.group(1) + wanted, text)
        (folder / (name + '.top')).write_text(text)
        (folder / 'x.mdp').write_text(mdp())
        command([gmx, 'grompp', '-f', 'x.mdp', '-c', str(gro), '-p', name + '.top', '-pp', 'pp.top', '-o', 'x.tpr',
                 '-maxwarn', '5'], folder)
        (FIXTURES / (name + '.top')).write_text(prune((folder / 'pp.top').read_text()))
    for f in ('gromacs-water-spce/1-dynamics/spce.itp', 'gromacs-decane-opls/1-dynamics/decane.itp'):
        shutil.copy(str(phases / f), str(folder))
    shutil.copy(str(cage / '1-prepare/posre.itp'), str(folder))
    rows = (share / 'spc216.gro').read_text().splitlines()
    keep('water', phases / 'gromacs-water-spce/1-dynamics/topol.top', 'SPC/E water', rows[2:-1], rows[-1], 'SOL 216\n')
    rows = (phases / 'gromacs-decane-opls/1-dynamics/start.gro').read_text().splitlines()
    keep('decane', phases / 'gromacs-decane-opls/1-dynamics/topol.top', 'n-decane, OPLS-AA', rows[2:2 + 640], rows[-1], 'DEC 20\n')
    rows = (cage / '4-dynamics/confout.gro').read_text().splitlines()
    protein = [r for r in rows[2:-1] if r[5:10].strip() not in ('SOL', 'NA', 'CL')]
    water = [r for r in rows[2:-1] if r[5:10].strip() == 'SOL'][:900]
    ions = [r for r in rows[2:-1] if r[5:10].strip() in ('NA', 'CL')]
    keep('trpcage', cage / '1-prepare/ecceSession.gmxtop', 'Trp-cage', protein + water + ions, rows[-1],
         'Protein_chain_A 1\nSOL 300\nNA 5\nCL 6\n')
    pdb = [r for r in (cage / '1-prepare/1l2y.pdb').read_text().split('ENDMDL')[0].splitlines()
           if r.startswith('ATOM') and r[17:20] == 'TRP']
    (folder / 'trp.pdb').write_text('\n'.join(pdb) + '\nTER\nEND\n')
    command([gmx, 'pdb2gmx', '-f', 'trp.pdb', '-ff', 'charmm27', '-water', 'none', '-ignh', '-o', 'trp.gro', '-p', 'trp.top',
             '-i', 'trpre.itp'], folder)
    rows = (folder / 'trp.gro').read_text().splitlines()
    chain = re.search(r'(?s)\[ molecules \].*?\n(\w+) +1', (folder / 'trp.top').read_text()).group(1)
    keep('tryptophan', folder / 'trp.top', 'tryptophan, CHARMM27', rows[2:-1], '   3.0 3.0 3.0', chain + ' 1\n')
    rows = (share / 'tip4p.gro').read_text().splitlines()
    (folder / 'tip4p.top').write_text('#include "charmm27.ff/forcefield.itp"\n#include "charmm27.ff/tip4p.itp"\n'
                                      '[ system ]\nTIP4P\n[ molecules ]\nSOL 216\n')
    keep('tip4p', folder / 'tip4p.top', 'TIP4P water', rows[2:2 + 864], rows[-1], 'SOL 216\n')
    # CHARMM27 with its torsion maps.
    pdb = [r for r in (cage / '1-prepare/1l2y.pdb').read_text().split('ENDMDL')[0].splitlines()
           if r.startswith('ATOM') and int(r[22:26]) >= 10]
    (folder / 'pep.pdb').write_text('\n'.join(pdb) + '\nTER\nEND\n')
    command([gmx, 'pdb2gmx', '-f', 'pep.pdb', '-ff', 'charmm27', '-water', 'tip3p', '-ignh', '-o', 'pep.gro', '-p', 'pep.top',
             '-i', 'pepre.itp'], folder)
    command([gmx, 'editconf', '-f', 'pep.gro', '-o', 'box.gro', '-c', '-box', '2.6', '2.2', '2.2'], folder)
    command([gmx, 'solvate', '-cp', 'box.gro', '-cs', 'spc216.gro', '-p', 'pep.top', '-o', 'wet.gro'], folder)
    rows = (folder / 'wet.gro').read_text().splitlines()
    atoms = [r for r in rows[2:-1] if r[5:10].strip() != 'SOL']
    water = [r for r in rows[2:-1] if r[5:10].strip() == 'SOL']
    ion = '%5dCL      CL%s' % (999, water[-3][15:])
    chain = re.search(r'(?s)\[ molecules \].*?\n(\w+) +1', (folder / 'pep.top').read_text()).group(1)
    keep('peptide', folder / 'pep.top', 'residues 10 to 20 of 1L2Y, CHARMM27, TIP3P', atoms + water[:-3] + [ion], rows[-1],
         chain + ' 1\nSOL %d\nCL 1\n' % (len(water) // 3 - 1))
    # Six bent, twisted chains, each its own geometry.
    atoms = []
    for m in range(6):
        for i, (x, y, z) in enumerate(((0, 0, 0), (0.15, 0.01, 0), (0.21, 0.15, 0), (0.33, 0.17, 0.09))):
            turn = 0.4 * m
            y, z = (y, z) if i < 3 else (0.15 + 0.09 * math.cos(turn), 0.09 * math.sin(turn) - 0.03)
            atoms.append('%5d%-5s%5s%5d%8.3f%8.3f%8.3f' % (m + 1, 'PER' if m < 3 else 'RBF', ('C1', 'C2', 'C3', 'N4')[i],
                                                         4 * m + i + 1, x + 0.6 + 0.02 * m, y + 0.45 * m + 0.3, z + 1.2))
    (FIXTURES / 'terms.gro').write_text('\n'.join(['every function', '%5d' % len(atoms)] + atoms + ['   3.0 3.0 3.0']) + '\n')
    found = {}
    for name, more in SYSTEMS.items():
        found[name] = gromacs(gmx, folder, *files(name, folder), settings=mdp(**more))[0]
    (FIXTURES / 'references.json').write_text(json.dumps(found, indent=1, sort_keys=True) + '\n')


# -- without a program ----------------------------------------------------------
def reader():
    ff = read_gromacs(FIXTURES / 'terms.top')
    per, rbf = ff.molecules['PER'], ff.molecules['RBF']
    check([t.values for t in per.dihedrals] == [(180.0, 2.0, 1.0), (60.0, 1.5, 2.0)],
          'a dihedral takes both terms of the exact match, not the wildcards', per.dihedrals)
    sigma, epsilon = ff.lj('AA', 'AB')
    check(abs(4 * epsilon * sigma ** 6 - 1.7e-3) < 1e-9 and per.pairs[0].epsilon == epsilon / 2,
          'C6 and C12 of a pair of types, halved for 1-4', (sigma, epsilon, per.pairs))
    check((rbf.atoms[0].mass, rbf.atoms[1].mass) == (12.5, 12.011), 'the mass of the atom goes before that of its type')
    field = LammpsForceField(read_gromacs(FIXTURES / 'trpcage.top'), Settings(constraints='h-bonds'))
    check('special_bonds lj 0 0 0.5 coul 0 0 0.8333' in field.before, 'AMBER: 1-4 terms through special_bonds', field.before)
    field = LammpsForceField(read_gromacs(FIXTURES / 'tryptophan.top'), Settings())
    check('special_bonds lj 0 0 0 coul 0 0 0' in field.before and 'lj/charmm/coul/charmm 0.1 0.2' in field.before[2], 'CHARMM: 1-4 terms with the dihedrals', field.before)


def hydrogens(folder):
    """What fix shake holds goes by element: the names say nothing."""
    text = (FIXTURES / 'decane.top').read_text()
    def held(changed):
        (folder / 'names.top').write_text(changed)
        field = LammpsForceField(read_gromacs(folder / 'names.top'), Settings(constraints='h-bonds'))
        return len(field.held(field.used[0])), field.shake_bonds
    plain = held(text)
    check(plain[0] == 22, 'decane has 22 bonds with hydrogen to hold', plain)
    digits = re.sub(r'(?m)^(\d+ opls_140 1 DEC )H', r'\g<1>1H', text)
    check(digits != text and held(digits) == plain, 'hydrogens named 1H are held as well', held(digits))
    carbons = re.sub(r'(?m)^(\d+ opls_13\d 1 DEC )C', r'\1HC', text)
    check(carbons != text and held(carbons) == plain, 'a heavy atom named H... is no hydrogen', held(carbons))
    heavy = re.sub(r'(?m)^(\d+ opls_140 .* )1\.008$', r'\g<1>4.032', text)
    check(heavy != text and held(heavy)[0] == 22, 'hydrogens made heavier are still hydrogens', held(heavy))


def refusals(folder):
    text = (FIXTURES / 'terms.top').read_text()
    cases = [
        ('bond function 2', text.replace('1 2 1 0.151 210000', '1 2 2 0.151 210000'), 'RBF, [ bonds ] 1 2 2 0.151 210000: function 2'),
        ('angle function 2', text.replace('1 2 3 1 109.0 350', '1 2 3 2 109.0 350'), 'function 2 is not converted'),
        ('dihedral function 8', text.replace('1 2 3 4 1 -45.0 2.5 2', '1 2 3 4 8 1 2'), 'function 8 is not converted'),
        ('pair function 2', text.replace('[ pairs ]\n1 4 1', '[ pairs ]\n1 4 2 0.5 0.1 0.1 0.3 0.1'), 'function 2'),
        ('Buckingham', text.replace('1 1 yes', '2 1 yes'), 'Buckingham'),
        ('an unknown cmap', text.replace('[ system ]', '[ cmap ]\n1 2 3 4 1 1\n[ system ]'), 'no torsion map (CMAP) for'),
        ('virtual sites', text.replace('[ system ]', '[ virtual_sites3 ]\n4 1 2 3 1 0.1 0.1\n[ system ]'), '[ virtual_sites3 ]'),
        ('missing parameters', text.replace('BA BB 1 0.145 250000\n', ''), 'no parameters for BA-BB'),
        ('a fifth power', text.replace('-5.0 0.0', '-5.0 1.0'), 'C5'),
        ('a phase of 60.5', text.replace('9 60.0', '9 60.5'), '60.5'),
        ('a chiral improper', text.replace('2 0.0 30.0', '2 35.26 30.0'), '35.26'),
        ('nrexcl 2', text.replace('RBF 3\n[ atoms ]', 'RBF 2\n[ atoms ]'), 'the pair 1-4 is in the nonbonded sum'),
    ]
    for what, changed, words in cases:
        said = 'nothing'
        (folder / 'bad.top').write_text(changed)
        try:
            LammpsForceField(read_gromacs(folder / 'bad.top'), Settings())
        except ForceFieldError as e:
            said = str(e)
        check(changed != text and words in said, 'refused by name: ' + what, said)
    methane = ('[ defaults ]\n1 2 yes 0.5 0.8333\n[ atomtypes ]\nc3 6 12.01 0 A 0.34 0.45\nhc 1 1.008 0 A 0.26 0.07\n'
               '[ moleculetype ]\nCH4 3\n[ atoms ]\n1 c3 1 CH4 C 1 0\n' +
               ''.join('%d hc 1 CH4 H%d 1 0\n' % (i, i) for i in range(2, 6)) + '[ bonds ]\n' +
               ''.join('1 %d 1 0.109 280000\n' % i for i in range(2, 6)) + '[ molecules ]\nCH4 1\n')
    (folder / 'bad.top').write_text(methane)
    ff = read_gromacs(folder / 'bad.top')
    field = LammpsForceField(ff, Settings(constraints='h-bonds'))
    check(not field.shake_bonds and 'CH4, atoms 1-2-3-4-5' in field.notes[0], 'four bonds with H on one atom stay flexible, with a note', field.notes)
    check(LammpsForceField(ff, Settings()).before[2] == 'pair_style lj/cut 10', 'no Coulomb sum without charges')
    for line, words in (('constraints = all-bonds', 'all-bonds'),
                        ('coulombtype = Reaction-Field\nepsilon_rf = 78', 'epsilon-rf = 78')):
        (folder / 'bad.mdp').write_text(line + '\n')
        try:
            read_mdp(folder / 'bad.mdp')
            said = 'nothing'
        except ForceFieldError as e:
            said = str(e)
        check(words in said, 'refused by name: ' + line.replace('\n', ', '), said)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--update', action='store_true')
    args = parser.parse_args()
    lmp, gmx = shutil.which('lmp'), shutil.which('gmx')
    top = Path(tempfile.mkdtemp(prefix='ecce-molecules-'))
    try:
        if args.update:
            update(gmx, top)
        reader()
        hydrogens(top)
        refusals(top)
        if not lmp:
            print('note  lmp is not installed: no energies')
            return check.finish() or 77
        stored = json.loads((FIXTURES / 'references.json').read_text())
        for name, more in SYSTEMS.items():
            settings = mdp(**more)
            (top / 'x.mdp').write_text(settings)
            top_gro = files(name, top)
            field = LammpsForceField(read_gromacs(top_gro[0]), read_mdp(top / 'x.mdp'), accuracy=1e-8)
            terms, pull = lammps(lmp, top, field, top_gro[1])
            compare(name, field, stored[name], terms)
            if gmx and not args.update:
                now, there = gromacs(gmx, top, *top_gro, settings=settings)
                check(all(abs(now[t] - stored[name][t]) <= max(0.01, 1e-4 * abs(now[t])) for t in TERMS),
                      '%s: GROMACS gives the stored numbers' % name, now)
                if name.partition(';')[0].partition(',')[0] in FORCES:
                    forces(name, field, there, pull)
    finally:
        shutil.rmtree(str(top), ignore_errors=True)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
