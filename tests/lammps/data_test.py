#!/usr/bin/env python3
"""The LAMMPS data file: charges, molecules, bonds, angles, ClayFF and MINFF (#1172).

    tests/lammps/data_test.py [--update]

Decks against golden/*.lmpin, refusals that must name what is missing, and, with
lmp, energies against numbers LAMMPS had no part in: Coulomb's law for an ion
pair, the Madelung constant of rock salt, and, with gmx, GROMACS on the same
mineral (each term: bonds, angles, Lennard-Jones, electrostatics).
"""
import argparse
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
from systems import PARSERS, REPO, Checker, deck, readPdb, repeat, run, thermo    # noqa: E402

check = Checker()
MD, MIN = 'Molecular Dynamics', 'Geometry'
CELLS = REPO / 'third_party/minff/unit_cells'
KAOLINITE = readPdb(CELLS / 'Kaolinite_GII_0.0487.pdb')
NACL = 'Na 0.0874 2.33; Cl 0.1 4.40'
SALT = ([('Na', [0, 0, 0]), ('Na', [0, 2.82, 2.82]), ('Na', [2.82, 0, 2.82]), ('Na', [2.82, 2.82, 0]),
         ('Cl', [2.82, 0, 0]), ('Cl', [0, 2.82, 0]), ('Cl', [0, 0, 2.82]), ('Cl', [2.82, 2.82, 2.82])],
        [[5.64, 0, 0], [0, 5.64, 0], [0, 0, 5.64]])
COULOMB = 332.06371          # kcal A / mol e^2, LAMMPS' constant in real units
KJ = 4.184


def waters():
    """Kaolinite with its cell lengthened and three water molecules in the gap."""
    atoms, cell = repeat(*KAOLINITE, n=(2, 1, 1))
    cell = cell[:2] + [[cell[2][0], cell[2][1], cell[2][2] + 8.0]]
    top = max(r[2] for _, r in atoms)
    for x, y in ((2.0, 2.0), (5.5, 5.0), (8.0, 1.5)):
        o = [x, y, top + 3.5]
        atoms = atoms + [('O', o), ('H', [o[0] + 0.81, o[1] + 0.58, o[2]]), ('H', [o[0] - 0.81, o[1] + 0.58, o[2]])]
    return atoms, cell


CASES = {
    'nacl': (SALT, dict(LJParameters=NACL, Charges='Na 1; Cl -1')),
    'nacl-pair-metal': (([('Na', [0, 0, 0]), ('Cl', [2.8, 0, 0])], None),
                        dict(LJParameters=NACL, Charges='Na 1; Cl -1', Units='metal')),
    'kaolinite-clayff': (KAOLINITE, dict(theory='ClayFF')),
    'kaolinite-clayff-bend': (KAOLINITE, dict(theory='ClayFF', ClayffBend='Pouvreau 2017 (Al, Mg)')),
    'kaolinite-minff': (KAOLINITE, dict(theory='MINFF', MinffAngle='250')),
    'kaolinite-water-clayff': (waters(), dict(theory='ClayFF', ClayffBend='Pouvreau 2017 (Al, Mg)', Units='metal')),
}
REFUSED = [
    ('a charge for an absent element', SALT, dict(LJParameters=NACL, Charges='Na 1; Br -1'), 'a charge for Br'),
    ('no charges given', SALT, dict(LJParameters=NACL, Charges=''), 'no charge for Na, Cl'),
    ('a charge for one element only', SALT, dict(LJParameters=NACL, Charges='Na 1'), 'no charge for Cl'),
    ('a charge that is no number', SALT, dict(LJParameters=NACL, Charges='Na one'), "'Na one' is not"),
    ('ClayFF without a cell', (KAOLINITE[0], None), dict(theory='ClayFF'), 'needs a periodic cell'),
    ('ClayFF without parameters for a type', readPdb(CELLS / 'Hectorite_F_Breu_2008_GII_0.0714.pdb'),
     dict(theory='ClayFF'), 'no parameters for the atom types F-'),
    ('a structure ClayFF does not know', SALT and ([('C', [0, 0, 0]), ('C', [1.5, 1, 1])], [[4, 0, 0], [0, 4, 0], [0, 0, 4]]),
     dict(theory='ClayFF'), 'ClayFF: '),
    ('MINFF with water', waters(), dict(theory='MINFF'), 'rigid water model'),
    ('an unknown bend', KAOLINITE, dict(theory='ClayFF', ClayffBend='x'), "'x' is not offered"),
    ('an unknown theory', SALT, dict(theory='COMB'), "unsupported theory 'COMB'"),
]


def energies(lmp, folder, text):
    """The terms of the starting energy; adds them to the deck's own output."""
    text = re.sub(r'(?m)^thermo_style custom .*$', 'thermo_style custom step pe ebond eangle evdwl ecoul elong', text)
    text = re.sub(r'(?ms)^velocity .*?^run \d+$', 'run 0', text)
    (Path(folder) / 'lammps.lmpin').write_text(text)
    rc, log, out = run(lmp, folder, text)
    rows = thermo(log)
    if not check(rc == 0 and rows, 'LAMMPS ran %s' % Path(folder).name, log + out):
        return None
    return rows[0]


def gromacs(gmx, folder, atoms, cell, forcefield, extra, water=()):
    """GROMACS' terms, kcal/mol, on the topology minff_topology.py writes for
    ATOMS, with WATER (O H H ...) added as its own SPC molecules."""
    folder.mkdir()
    top = folder / 'top'
    # As conf.gro will hold them: MINFF's angles are those of the structure.
    atoms = [(s, [round(x, 2) for x in r]) for s, r in atoms]
    sys.path.insert(0, str(PARSERS))
    from lammps_data import Box
    import lammps_topology
    (folder / 's.pdb').write_text(lammps_topology.pdb(atoms, Box(cell)))
    subprocess.run([sys.executable, str(REPO / 'scripts/minff_topology.py'), 'build', str(folder / 's.pdb'), '-o', str(top),
                    '--forcefield', forcefield] + extra, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    (folder / 'x.mdp').write_text('integrator = md\nnsteps = 0\ncutoff-scheme = Verlet\nverlet-buffer-tolerance = -1\n'
                                  'rlist = 1.0\nvdwtype = cut-off\nvdw-modifier = None\nrvdw = 1.0\nDispCorr = no\n'
                                  'coulombtype = PME\ncoulomb-modifier = None\nrcoulomb = 1.0\newald-rtol = 1e-7\n'
                                  'fourierspacing = 0.06\npme-order = 8\nnstenergy = 1\nperiodic-molecules = yes\n')
    if water:
        rows = (top / 'conf.gro').read_text().splitlines()
        rows[1] = str(len(atoms) + len(water))
        rows[-1:-1] = ['%5dSOL  %5s%5d%8.3f%8.3f%8.3f' % ((i // 3 + 2, ('OW', 'HW1', 'HW2')[i % 3], len(atoms) + i + 1) +
                       tuple(x / 10 for x in r)) for i, (_, r) in enumerate(water)]
        (top / 'conf.gro').write_text('\n'.join(rows) + '\n')
        with open(str(top / 'topol.top'), 'a') as handle:
            handle.write('SOL %d\n' % (len(water) // 3))
    atoms = atoms + list(water)
    env = dict(os.environ, GMX_MAXBACKUP='-1', OMP_NUM_THREADS='2')
    for argv in (['grompp', '-f', 'x.mdp', '-c', 'top/conf.gro', '-p', 'top/topol.top', '-o', 'x.tpr', '-maxwarn', '5'],
                 ['mdrun', '-s', 'x.tpr', '-deffnm', 'x', '-ntmpi', '1', '-ntomp', '2', '-nb', 'cpu']):
        done = subprocess.run([gmx] + argv, cwd=str(folder), env=env, stdout=subprocess.PIPE,
                              stderr=subprocess.STDOUT, universal_newlines=True, timeout=600)
        if done.returncode:
            check(False, 'gmx ' + argv[0], done.stdout)
            return None, None
    log = (folder / 'x.log').read_text()
    block = log[log.index('Energies (kJ/mol)'):].split('\n\n')[0].splitlines()[1:]
    terms = {}
    for names, values in zip(block[::2], block[1::2]):
        for i in range(0, len(values), 15):
            terms[names[i:i + 15].strip()] = float(values[i:i + 15]) / KJ
    gro = (top / 'conf.gro').read_text().splitlines()
    placed = [(s, [10 * float(row[20 + 8 * k:28 + 8 * k]) for k in range(3)]) for (s, _), row in zip(atoms, gro[2:])]
    return terms, placed


def waterOnce(folder):
    """min.itp may or may not list the terms of the structure's water (#1470):
    the same bonds, angles and exclusions follow, each of them once."""
    sys.path.insert(0, str(PARSERS))
    from lammps_data import Box
    import lammps_topology as lt
    folder.mkdir()
    atoms, cell = waters()
    (folder / 's.pdb').write_text(lt.pdb(atoms, Box(cell)))
    subprocess.run([sys.executable, str(REPO / 'scripts/minff_topology.py'), 'build', str(folder / 's.pdb'), '-o',
                    str(folder / 'top'), '--forcefield', 'clayff'], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    itp = folder / 'top/min.itp'
    bare = re.sub(r'(?ms)^; Water of the structure:.*?^#endif\n+(?=\[ exclusions)', '', itp.read_text())
    bare = re.sub(r'(?ms)^\[ exclusions \].*?(?=^#|^\[|\Z)', '', bare)
    n = len(atoms)
    wet = [(i + 1, i + 2, i + 3) for i in range(n - 9, n, 3)]
    bonds = ''.join('%d %d 1 0.1 463700\n%d %d 1 0.1 463700\n' % (o, h, o, k) for o, h, k in wet)
    listed = [re.search(r'(?m)^\s*%d\s+%d\s' % w[:2], bare) for w in wet]
    if not all(listed):
        bare += '\n[ bonds ]\n' + bonds
    full = bare + '\n#ifdef RIGID_WATER\n[ settles ]\n' + ''.join('%d 1 0.1 0.1633\n' % o for o, _, _ in wet) + \
        '#else\n[ angles ]\n' + ''.join('%d %d %d 1 109.47 383\n' % (h, o, k) for o, h, k in wet) + \
        '#endif\n[ exclusions ]\n' + ''.join('%d %d %d\n%d %d\n' % (o, h, k, h, k) for o, h, k in wet)
    got = []
    for text in (bare, full):
        itp.write_text(text)
        m = lt.Mineral(lt.Topology(str(folder / 'top/topol.top')), 'clayff')
        got.append((sorted(map(str, m.bonds)),
                    sorted((min(i, k), j, max(i, k), p) for i, j, k, p in m.angles), m.special, m.atoms))
    centres = [j for _, j, _, _ in got[1][1]]
    check(got[0] == got[1] and centres == [o - 1 for o, _, _ in wet],
          'water listed in min.itp or not: each bond and angle once', (got[0][1], got[1][1]))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--update', action='store_true')
    update = ap.parse_args().update
    try:
        import numpy, scipy, tqdm      # noqa: F401,E401  (atomipy's)
    except ImportError as exc:
        print('SKIP: atomipy needs numpy, scipy and tqdm: %s' % exc)
        return 77
    top = Path(tempfile.mkdtemp(prefix='lammps-data-'))
    lmp, gmx = shutil.which('lmp'), shutil.which('gmx')
    try:
        for name, ((atoms, cell), settings) in CASES.items():
            text, err = deck(top / name, atoms, cell, MD, Ensemble='NVE', Steps=10, **settings)
            golden = HERE / 'golden' / (name + '.lmpin')
            if text is not None and update:
                golden.write_text(text)
            check(text is not None and golden.exists() and text == golden.read_text(), 'deck ' + name, err or text)
        for what, (atoms, cell), settings, words in REFUSED:
            text, err = deck(top / re.sub(r'\W', '_', what), atoms, cell, MD, **settings)
            check(text is None and words in err, 'refused: ' + what, err or text)
        wet = (HERE / 'golden/kaolinite-water-clayff.lmpin').read_text()
        rows = re.findall(r'(?m)^\d+ (\d+) (\d+) (-?[\d.]+) -?[\d.]+ -?[\d.]+ -?[\d.]+$', wet)
        check(abs(sum(float(q) for _, _, q in rows)) < 1e-6 and len({m for m, _, _ in rows[-9:]}) == 3,
              'water has its own charges (net 0) and one molecule number each', rows[-9:])
        waterOnce(top / 'once')
        # The Layer Builder's rigid water in any orientation, one and several.
        atoms, cell = repeat(*KAOLINITE, n=(2, 1, 1))
        cell = cell[:2] + [[cell[2][0], cell[2][1], cell[2][2] + 9.0]]
        high = max(r[2] for _, r in atoms)
        for count in (1, 4):
            wet_atoms = list(atoms)
            for i in range(count):
                o, a, h = [2.0 + 2.4 * i, 2.0 + 1.5 * (i % 2), high + 3.6], 0.7 * i, math.radians(104.52 / 2)
                for symbol, x, y in (('O', 0, 0), ('H', math.sin(h), math.cos(h)), ('H', -math.sin(h), math.cos(h))):
                    wet_atoms.append((symbol, [o[0] + 0.9572 * x, o[1] + 0.9572 * y * math.cos(a), o[2] + 0.9572 * y * math.sin(a)]))
            text, err = deck(top / ('wet%d' % count), wet_atoms, cell, MD, theory='ClayFF')
            charges = [float(q) for q in re.findall(r'(?m)^\d+ \d+ \d+ (-?[\d.]+) \S+ \S+ \S+$', text or '')]
            check(len(charges) == len(wet_atoms) and abs(sum(charges)) < 1e-6 and charges[-3:] == [-0.82, 0.41, 0.41],
                  'kaolinite with %d water: net charge 0, water -0.82, 0.41, 0.41' % count, err or (sum(charges), charges[-3:]))
        path = top / 'net.lmpin'
        path.write_text(wet.replace(' 0.41 ', ' 0.5 '))
        out = subprocess.run([sys.executable, str(PARSERS / 'verifyinput'), '-f', str(path), '-c', 'LAMMPS'],
                             stdout=subprocess.PIPE, universal_newlines=True).stdout
        check('UNSURE' in out and 'net charge of 0.540 e' in out, 'the checker mentions a net charge', out)
        if not lmp:
            print('SKIP: lmp (LAMMPS) is not installed; the decks above were checked, no energies')
            return check.finish() or 77

        text, _ = deck(top / 'pair', [('Na', [0, 0, 0]), ('Cl', [1.0, 2.0, 2.0])], None, MD, Ensemble='NVE',
                       LJParameters=NACL, Charges='Na 1; Cl -1')
        e = energies(lmp, top / 'pair', text)
        eps, sig = math.sqrt(0.0874 * 0.1), (2.33 + 4.40) / 2
        want = -COULOMB / 3 + 4 * eps * ((sig / 3) ** 12 - (sig / 3) ** 6)
        check(e and abs(e['PotEng'] - want) < 1e-6 * abs(want), 'ion pair: %.6f is -k/r + Lennard-Jones, %.6f kcal/mol' % (
            e['PotEng'] if e else 0, want))
        atoms, cell = repeat(*SALT, n=(4, 4, 4))
        text, _ = deck(top / 'salt', atoms, cell, MD, Ensemble='NVE', LJParameters='Na 0 0; Cl 0 0', KspaceAccuracy='1e-7',
                       Charges='Na 1; Cl -1')
        e = energies(lmp, top / 'salt', text)
        got = -(e['E_coul'] + e['E_long']) / 256 * 2.82 / COULOMB if e else 0
        check(abs(got - 1.747565) < 2e-5, 'rock salt: Madelung constant %.6f (1.747565)' % got)

        atoms, cell = waters()
        text, _ = deck(top / 'warm', *repeat(atoms, cell, n=(1, 2, 1)), runtype=MD, theory='ClayFF', Ensemble='NVE',
                       Temperature=300, TimeStep=0.5, Steps=2000, ThermoEvery=50, ClayffBend='Pouvreau 2017 (Al, Mg)')
        rc, log, out = run(lmp, top / 'warm', text)
        rows = thermo(log)
        if check(rc == 0 and len(rows) == 41, 'wet kaolinite runs 1 ps', log + out):
            late = [row['TotEng'] for row in rows[10:]]
            kinetic = sum(row['KinEng'] for row in rows) / len(rows)
            check(max(late) - min(late) < 0.02 * kinetic, 'its energy varies %.3f of %.1f kcal/mol kinetic' % (
                max(late) - min(late), kinetic))

        if not gmx:
            print('note  gmx is not installed: no comparison of the minerals')
        else:
            big = repeat(*KAOLINITE, n=(5, 3, 3))
            wide = (big[0], big[1][:2] + [[big[1][2][0], big[1][2][1], big[1][2][2] + 8.0]])
            top_z = max(r[2] for _, r in big[0])
            sea = []
            for i in range(12):
                o = [3.0 + 5.5 * (i % 4), 3.0 + 7.0 * (i // 4), top_z + 3.0 + 0.4 * (i % 3)]
                sea += [('O', o), ('H', [o[0] + 0.82, o[1] + 0.56, o[2]]), ('H', [o[0] - 0.80, o[1] + 0.60, o[2] + 0.1])]
            for name, (atoms, cell), forcefield, extra, settings in (
                    ('clayff', big, 'clayff', [], {}),
                    ('clayff-bend', big, 'clayff', ['--clayff-bend', 'moh'], dict(ClayffBend='Pouvreau 2017 (Al, Mg)')),
                    ('clayff-water', wide, 'clayff', ['--clayff-bend', 'moh2004'], dict(ClayffBend='Cygan 2004 (all metals)')),
                    ('minff', big, 'minff', ['--angle-k', '500'], {})):
                want, placed = gromacs(gmx, top / ('gmx-' + name), atoms, cell, forcefield, extra,
                                       sea if name.endswith('water') else ())
                if want is None:
                    continue
                text, err = deck(top / name, placed, cell, MD, Ensemble='NVE', theory=dict(
                    clayff='ClayFF', minff='MINFF')[forcefield], TailCorrection=0, KspaceAccuracy='1e-7', **settings)
                if not check(text is not None, 'deck ' + name, err):
                    continue
                e = energies(lmp, top / name, text)
                if not e:
                    continue
                pairs = [('Lennard-Jones', e['E_vdwl'], want['LJ (SR)']),
                         ('electrostatics', e['E_coul'] + e['E_long'], want['Coulomb (SR)'] + want['Coul. recip.']),
                         ('bonds', e['E_bond'], want.get('Bond', 0) + want.get('Morse', 0)),
                         ('angles', e['E_angle'], want.get('Angle', 0))]
                for term, a, b in pairs:
                    # GROMACS works from positions and cells rounded to 0.001 and 0.00001 nm.
                    check(abs(a - b) < max(2e-4 * abs(b), 0.02), '%s: %s %.4f, GROMACS %.4f kcal/mol' % (name, term, a, b))
    finally:
        shutil.rmtree(str(top), ignore_errors=True)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
