#!/usr/bin/env python3
"""A Martini 3 system prepared for GROMACS, in LAMMPS (#1207).

The same beads at the same positions must have the same energy in both
programs, term by term.  The systems are made here by ECCE's bilayer builder
(POPC; POPC with cholesterol; a mixture of DOPC, POPG, DPPE and cholesterol in salt water),
a box of water with ions, and a strand with the terms lipids do not have
(cosine angles, restricted bending, proper dihedrals, a constraint).

    martini_test.py               translation, refusals; energies with lmp
    martini_test.py --update      new positions and GROMACS numbers (needs gmx)

Without gmx the stored numbers of GROMACS are the reference; with it the forces
are compared as well.  Exit status 77 (CTest SKIP) without lmp.
"""
import argparse
import json
import math
import random
import shutil
import subprocess
import sys
import tempfile
from itertools import combinations
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from systems import PARSERS, REPO, Checker, thermo    # noqa: E402
from molecules_test import command, gromacs    # noqa: E402
from prepared_test import MD, make as deck, run    # noqa: E402
sys.path.insert(0, str(PARSERS))
import lammps_job    # noqa: E402
from gmx_beads import structure    # noqa: E402
from lammps_martini import COULOMB    # noqa: E402
from lammps_molecules import field, read_gro    # noqa: E402
from md_forcefield import KJ_PER_KCAL, ForceFieldError, martini, read_gromacs, read_mdp    # noqa: E402

check = Checker()
FIXTURES = HERE / 'fixtures/martini'
BUILDER = REPO / 'packs/MARTINI/parsers/martini_bilayer.py'
SYSTEMS = {'POPC': ['--lipids', 'POPC:18', '--water', '8'],
           'cholesterol': ['--lipids', 'POPC:14,CHOL:6', '--water', '8'],
           'mixture': ['--lipids', 'DOPC:8,POPG:5,DPPE:3,CHOL:4', '--water', '10', '--salt', '0.3'],
           'water': None, 'strand': None}
# As the builder's production.mdp.
MDP = """integrator = md
nsteps = 0
continuation = no
cutoff-scheme = Verlet
nstlist = 20
rlist = 1.35
verlet-buffer-tolerance = -1
coulombtype = reaction-field
rcoulomb = 1.1
epsilon_r = 15
epsilon_rf = 0
vdwtype = cutoff
vdw-modifier = Potential-shift-verlet
rvdw = 1.1
lincs-order = 8
lincs-iter = 4
nstenergy = 1
nstfout = 1
"""
TERMS = ('bond', 'angle', 'torsion', 'LJ', 'Coulomb')       # torsion: proper and improper, which LAMMPS counts otherwise
STRAND = """
[ moleculetype ]
STRAND 1
[ atoms ]
1 P2  1 GLY BB1 1 0
2 Q5  1 GLY BB2 2 -1
3 SP2 1 GLY BB3 3 0
4 Q1  1 GLY BB4 4 1
5 SC3 1 GLY SC1 5 0
6 SC3 1 GLY SC2 6 0
[ bonds ]
1 2 1 0.33 5000
2 3 1 0.33 5000
3 4 1 0.33 5000
4 5 1 0.33 5000
[ constraints ]
5 6 1 0.30
[ angles ]
1 2 3 2 120 40
2 3 4 10 130 25
3 4 5 1 110 30
4 5 6 10 120 50
[ dihedrals ]
1 2 3 4 1 60 5 1
2 3 4 5 2 0 10
3 4 5 6 2 35 20
[ exclusions ]
1 3
2 4
"""


def scatter(atoms, side, title, molecules):
    """The .gro text of atoms [(residue number, name, bead)] on shuffled grid sites, chains along x."""
    rng, n = random.Random(1), round(side / 0.5)
    rows, sites = [], [(i, j, k) for i in range(n) for j in range(n) for k in range(n)]
    chains = [i for i, a in enumerate(atoms) if a[1] == 'GLY' and a[2] == 'BB1']
    lines = [(j, k) for j in range(n) for k in range(n)]
    rng.shuffle(lines)
    taken = {}
    for c, (j, k) in zip(chains, lines):
        for m in range(6):
            taken[c + m] = (0.2 + 0.31 * m, 0.25 + 0.5 * j + 0.08 * (m % 2) + 0.03 * m, 0.25 + 0.5 * k + 0.06 * (m // 2 % 2))
    used = {lines[c] for c in range(len(chains))}
    free = [s for s in sites if s[1:] not in used]
    rng.shuffle(free)
    for i, (number, residue, name) in enumerate(atoms):
        x = taken.get(i) or [0.5 * s + 0.25 + rng.uniform(-0.02, 0.02) for s in free.pop()]
        rows.append('%5d%-5s%5s%5d%8.3f%8.3f%8.3f' % (number % 100000, residue, name, (i + 1) % 100000, *x))
    return '\n'.join([title, '%5d' % len(rows)] + rows + ['%10.5f' % side * 3]) + '\n'


def make(folder, name):
    """Writes the topology of a system and the builder's or a scattered start."""
    if SYSTEMS[name]:
        subprocess.run([sys.executable, str(BUILDER), '--out', str(folder)] + SYSTEMS[name], check=True, stdout=subprocess.DEVNULL)
        return folder / 'topol.top'
    # The builder's files have the parameters of the types in use only; take those of all we need.
    text = subprocess.run(['xz', '-dc', str(BUILDER.parent.parent / 'forcefield/martini_v3.0.0.itp.xz')], check=True,
                          stdout=subprocess.PIPE, universal_newlines=True).stdout
    types, rows, section = {'W', 'TQ5', 'P2', 'Q5', 'SP2', 'Q1', 'SC3'}, [], ''
    for line in text.splitlines():
        w = line.split(';')[0].split()
        if w and w[0] == '[':
            section = w[1]
            rows.append(line)
        elif w and set(w[:{'atomtypes': 1, 'nonbond_params': 2}.get(section, 0)]) <= types:
            rows.append(' '.join(w))
    counts = [('W', 940), ('NA', 30), ('CL', 30)] + ([('STRAND', 12)] if name == 'strand' else [])
    if name == 'strand':
        counts = counts[-1:] + [('W', 500)]
    text = '\n'.join(rows) + '\n'
    for bead, kind, q in (('W', 'W', 0), ('NA', 'TQ5', 1), ('CL', 'TQ5', -1)):
        text += '[ moleculetype ]\n%s 1\n[ atoms ]\n1 %s 1 %s %s 1 %d\n' % (bead, kind, bead, bead, q)
    top = folder / 'topol.top'
    top.write_text(text + STRAND + '[ system ]\n%s\n[ molecules ]\n' % name + ''.join('%s %d\n' % c for c in counts))
    atoms, number = [], 0
    for kind, count in counts:
        for _ in range(count):
            number += 1
            atoms += [(number, 'GLY', n) for n in ('BB1', 'BB2', 'BB3', 'BB4', 'SC1', 'SC2')] if kind == 'STRAND' else [(number, kind, kind)]
    (folder / 'conf.gro').write_text(scatter(atoms, 5.0 if name == 'water' else 4.5, name, counts))
    return top


def reference(gmx, folder, top, gro):
    found = gromacs(gmx, folder, top, gro, MDP)[0]
    found['torsion'] = found['dihedral'] + found['improper']
    return {t: found[t] for t in TERMS}


def update(gmx, folder):
    """Positions after a short minimisation and 2 ps of dynamics: off the grid, with every term in use."""
    FIXTURES.mkdir(exist_ok=True)
    stored = {}
    for name in SYSTEMS:
        where = folder / name
        where.mkdir()
        top = make(where, name)
        start, forces = 'conf.gro', MDP.split('continuation')[1].split('lincs')[0]
        for step, text in (('min', 'define = -DFLEXIBLE\nintegrator = steep\nnsteps = 500\nemtol = 100\ncontinuation' + forces),
                           ('run', 'integrator = md\ndt = 0.01\nnsteps = 200\ntcoupl = v-rescale\ntc-grps = System\ntau-t = 0.5\nref-t = 303\n'
                                   'gen-vel = yes\ngen-temp = 303\nlincs-order = 8\nlincs-iter = 2\ncontinuation' + forces)):
            (where / (step + '.mdp')).write_text(text)
            command([gmx, 'grompp', '-f', step + '.mdp', '-c', start, '-p', top.name, '-o', step + '.tpr', '-maxwarn', '5'], where)
            command([gmx, 'mdrun', '-deffnm', step, '-ntmpi', '1', '-ntomp', '1', '-nb', 'cpu'], where)
            start = step + '.gro'
        rows = (where / start).read_text().splitlines()
        gro = FIXTURES / (name + '.gro')
        gro.write_text('\n'.join([name] + [rows[1]] + [r[:44] for r in rows[2:-1]] + rows[-1:]) + '\n')
        stored[name] = reference(gmx, where, top, gro)
    (FIXTURES / 'references.json').write_text(json.dumps(stored, indent=1, sort_keys=True) + '\n')


def lammps(lmp, folder, made, gro):
    """(LAMMPS' terms, forces by atom) in GROMACS' units; the constants the two add differently
    and the reaction field of bonded pairs, a bond in LAMMPS, are put where GROMACS has them."""
    positions, velocities, cell = read_gro(gro)
    (folder / 'lammps.data').write_text(made.data(positions, cell, velocities))
    for name, content in made.files.items():
        (folder / name).write_text(content)
    fields = [n for (style, values, tag), n in made.kinds['bond'].rows.items() if tag == 'reaction field']
    (folder / 'x.lmpin').write_text(made.input() + ('compute e all bond/local engpot\ncompute t all property/local btype\n'
                                    'dump b all local 1 x.bonds c_t c_e\n'
                                    'dump_modify b format float %.10g\n' if made.kinds['bond'].rows else '') + 'dump f all custom 1 x.forces id fx fy fz\n'
                                    'dump_modify f sort id format float %.8g\n'
                                    'neighbor 2.5 bin\nthermo_style custom step ebond eangle edihed eimp evdwl ecoul\n'
                                    'thermo_modify format float %.10g\nrun 0\n')
    command([lmp, '-in', 'x.lmpin', '-log', 'x.log', '-screen', 'none'], folder)
    row = thermo((folder / 'x.log').read_text())[0]
    rows = [] if not made.kinds['bond'].rows else [r.split() for r in (folder / 'x.bonds').read_text().split('c_e')[-1].splitlines() if r.strip()]
    inside = sum(float(e) for t, e in rows if int(t) in fields)
    # harmonic/cut counts as van der Waals: the Coulomb energy of a pair of charges is spread over two columns.
    cut = made.settings.rcoulomb * 10
    beads = [a for name, count in made.ff.system for _ in range(count) for a in made.ff.molecules[name].atoms]
    squares = sum(a.charge ** 2 for a in beads)
    rest = spread(made, positions, cell, beads)
    got = {'bond': row['E_bond'] - inside, 'angle': row['E_angle'], 'torsion': row['E_dihed'] + row['E_impro'],
           'LJ': row['E_vdwl'] - rest, 'Coulomb': row['E_coul'] + rest + inside}
    # The energy of a charge in its own field: -q^2/c in coul/dsf, -3q^2/(4c) in GROMACS.
    got['Coulomb'] += COULOMB / made.settings.epsilon_r * squares / 4 / cut
    text = (folder / 'x.forces').read_text().split('fz\n')[-1]
    forces = [[float(v) * KJ_PER_KCAL * 10 for v in line.split()[1:]] for line in text.splitlines()]
    return {t: v * KJ_PER_KCAL for t, v in got.items()}, forces


def spread(made, positions, cell, beads):
    """The energy of harmonic/cut between the charges, which LAMMPS adds to the van der Waals column."""
    x, cut = made.placed(positions, cell), made.settings.rcoulomb * 10
    out, first = set(), 0
    for name, count in made.ff.system:
        m = made.ff.molecules[name]
        near = [p for p in m.excluded() if m.atoms[p[0]].charge and m.atoms[p[1]].charge]
        for _ in range(count):
            out.update((i + first, j + first) for i, j in near)
            first += len(m.atoms)
    total = 0.0
    for i, j in combinations([i for i, a in enumerate(beads) if a.charge], 2):
        d = [a - b for a, b in zip(x[i], x[j])]
        r = math.sqrt(sum((c - cell[k][k] * round(c / cell[k][k])) ** 2 for k, c in enumerate(d)))
        if r < cut and (i, j) not in out:
            total += beads[i].charge * beads[j].charge * (cut - r) ** 2
    return total * COULOMB / made.settings.epsilon_r / 2 / cut ** 3


def gromacsForces(gmx, folder):
    command([gmx, 'traj', '-f', 'x.trr', '-s', 'x.tpr', '-of', 'f.xvg', '-fp'], folder, '0\n')
    row = [r for r in (folder / 'f.xvg').read_text().splitlines() if r and r[0] not in '#@'][0].split()[1:]
    return [[float(v) for v in row[i:i + 3]] for i in range(0, len(row), 3)]


def translation(folder):
    """What needs neither program."""
    where = folder / 'words'
    where.mkdir()
    top = make(where, 'mixture')
    ff = read_gromacs(top)
    check(ff.beads(), 'the system is one of Martini beads')
    made = field(ff, martini())
    text = made.input()
    check('pair_style hybrid/overlay lj/cut 11 coul/dsf 0 11 harmonic/cut\n' in text and 'dielectric 15\n' in text and
          'special_bonds lj 0 1 1 coul 0 1 1\n' in text and 'pair_modify shift yes\n' in text, 'the nonbonded form of the reference settings')
    kinds = {t[0] for t in made.atomtypes if t[3]}
    check(kinds == {'P1', 'SC4', 'SC3', 'TC2', 'C2'} and any(t[0] == 'SC3' and t[2] == 0 for t in made.atomtypes),
          'cholesterol but its last bead is a rigid body', kinds)
    c = ff.molecules['CHOL']
    d = made.bodies['CHOL'].distances(c)
    check(abs(d[1, 2] - 3.4797) < 1e-6 and len(d) == 28, 'the body has the lengths of the topology')
    check(all(' 1000 ' in line for line in made.hold(True)) and all(' 0 ' in line for line in made.hold(False)) and
          len(made.hold(True)) >= 20, 'bonds hold the body in a minimisation only')
    (where / 'x.mdp').write_text(MDP)
    s = read_mdp(where / 'x.mdp')
    check(vars(s) == vars(martini()), 'the settings of the builder\'s .mdp are the ones used', vars(s))
    # Files made for the minimisation have bonds where the others have constraints.
    itp = where / 'martini_molecules.itp'
    itp.write_text('#define FLEXIBLE\n' + itp.read_text())
    soft = field(read_gromacs(top), martini())
    check(not soft.ff.molecules['CHOL'].constraints and soft.input() == text, 'the same from files with -DFLEXIBLE')
    top = make(where, 'strand')
    for what, old, new, words in (
            ('a ring of two hinged triangles', '5 6 1 0.30', '5 6 1 0.30\n4 5 1 0.30\n3 4 1 0.3', 'one rigid body'),
            ('a site on beads that move', '[ angles ]', '[ virtual_sites3 ]\n1 2 3 4 1 0.3 0.3\n[ angles ]', 'STRAND has the virtual site BB1'),
            ('a virtual site between two beads', '[ angles ]', '[ virtual_sites2 ]\n1 2 3 1 0.3\n[ angles ]', 'STRAND'),
            ('a bond that is not harmonic', '1 2 1 0.33 5000', '1 2 3 0.33 5000 1', 'STRAND')):
        text = top.read_text()
        (where / 'bad.top').write_text(text.replace(old, new))
        said = ''
        try:
            field(read_gromacs(where / 'bad.top'), martini())
        except ForceFieldError as e:
            said = str(e)
        check(old in text and words in said, 'refused by name: ' + what, said)
    print('      e.g. ' + said)


def decks(folder, lmp):
    """The way through ECCE: deck, run, restart, structure and frames of beads, MD Analysis."""
    prepared = folder / 'prepared'
    prepared.mkdir()
    top = make(prepared, 'cholesterol')
    (prepared / 'conf.gro').unlink()
    shutil.copy(str(FIXTURES / 'cholesterol.gro'), str(prepared))
    md = dict(Ensemble='NPT', Temperature=303, Steps=300, ThermoEvery=50, FrameEvery=100, WriteRestart=1)
    text, err = deck(folder / 'deck', MD, prepared, StageMinimise=1, MaxSteps=50, StageEquilibrate=1, EquilibrationSteps=100, **md)
    check(text and 'timestep 20\n' in text and 'rigid/nvt/small molecule temp 303 303 1000' in text and
          'fix integrate ecce_flexible npt temp 303 303 1000 x ' in text and ' couple xy\n' in text and 'pppm' not in text,
          'Martini\'s time step, coupling and electrostatics without being asked for', err)
    if not text:
        return
    where = folder / 'deck'
    (where / 'lammps.lmpin').write_text(text)
    said = subprocess.run([sys.executable, str(PARSERS / 'lammps_mdsystem.py'), str(where / 'lammps.lmpin')], check=True,
                          stdout=subprocess.PIPE, universal_newlines=True).stdout
    beads = 28 * 12 + 12 * 9 + 320
    check(said.count(' POPC\n') == 336 and said.count(' CHOL\n') == 108 and said.count('\natom ') == beads, 'MD Analysis knows the molecules', said[:500])
    (where / 'x.param').write_text('inputFile: lammps.lmpin\n')
    subprocess.run([sys.executable, str(PARSERS / 'lammps.launchpp'), '-p', 'x.param'], cwd=str(where), check=True)
    made = (where / 'ecce-structure.mvm').read_text()
    text2 = structure(str(prepared / 'topol.top'), str(prepared / 'cholesterol.gro'), str(prepared / 'production.mdp'))

    def block(text, key, columns):
        rows = text.split(key)[1].split('\n')[1:]
        rows = rows[1:] if rows[0].endswith(':') else rows
        n = int(text.split(key)[1].split('\n')[0])
        return [tuple(r.split()[c] for c in columns) for r in rows[:n]]

    def drawn(text):
        names = [r[0] for r in block(text, 'bead_types: ', (3,))]
        size = {r[1]: r[0] for r in block(text, 'bead_types: ', (0, 3))}
        rest = text.split('bead_list:\n')[1].split()[:beads]
        return size, [names[int(k) - 1] for k in rest]
    check(drawn(made) == drawn(text2), 'the same beads as for GROMACS: names and sizes')
    pairs = [{tuple(sorted(map(int, b))) for b in block(t, 'num_bonds: ', (0, 1))} if 'num_bonds: ' in t else set() for t in (made, text2)]
    check(pairs[0] and pairs[0] == pairs[1], 'and the same bonds drawn', [len(p) for p in pairs])
    if not lmp:
        return
    (where / 'files').mkdir()
    done = subprocess.run(['sh', '-c', 'lmp=lmp\n' + lammps_job.POTENTIAL.replace('@inFile@', '../lammps.lmpin') + 'echo "$lmpMissing"; ls'],
                          cwd=str(where / 'files'), stdout=subprocess.PIPE, universal_newlines=True)
    check(done.stdout.split() == ['lammps.tables'], 'the job takes the tables from the deck and looks for no other file', done.stdout)
    code, log, out = run(lmp, where, text)
    rows = thermo(log) if code == 0 else [{}]
    check(code == 0 and rows[-1]['Step'] == 400 and abs(rows[-1]['Temp'] - 303) < 40, 'minimised, equilibrated and run', out[-900:])
    if code:
        return
    frames = subprocess.run([sys.executable, str(PARSERS / 'lammps.geomtrace')], stdin=(where / 'lammps.lammpstrj').open(),
                            cwd=str(where), stdout=subprocess.PIPE, universal_newlines=True).stdout
    check(frames.count('key: BEADTRACE') >= 3 and 'GEOMTRACE' not in frames and 'sigma' not in frames, 'the frames are of beads, in Angstrom', frames[:200])
    text, err = deck(folder / 'on', MD, prepared, ContinueFrom='x', **dict(md, Steps=10, ThermoEvery=10))
    shutil.copy(str(where / 'lammps.restart.end'), str(folder / 'on/lammps.continue'))
    check(all('\n# ' + x in (text or '') for x in ('molecules: ', 'bead 1 ', 'bonds drawn: ')), 'a continued run still names its beads', err)
    code, log, out = run(lmp, folder / 'on', text)
    check(code == 0 and abs(thermo(log)[0]['PotEng'] - rows[-1]['PotEng']) < 0.05, 'a restart goes on where it ended',
          (thermo(log)[:1] if code == 0 else '', rows[-1], out[-600:]))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--update', action='store_true')
    args = parser.parse_args()
    lmp, gmx = shutil.which('lmp'), shutil.which('gmx')
    top = Path(tempfile.mkdtemp(prefix='ecce-martini-'))
    try:
        if args.update:
            update(gmx, top)
        translation(top)
        decks(top, lmp)
        if not lmp:
            print('note  lmp is not installed: no energies')
            return check.finish() or 77
        stored = json.loads((FIXTURES / 'references.json').read_text())
        for name in SYSTEMS:
            where = top / ('run ' + name)
            where.mkdir()
            topology, gro = make(where, name), FIXTURES / (name + '.gro')
            made = field(read_gromacs(topology), martini())
            want = reference(gmx, where, topology, gro) if gmx else stored[name]
            got, forces = lammps(lmp, where, made, gro)
            print('      %-12s %14s %14s %10s' % (name, 'GROMACS', 'LAMMPS', 'kJ/mol'))
            for t in TERMS:
                if abs(want[t]) + abs(got[t]) > 1e-9:
                    print('      %-12s %14.4f %14.4f %10.4f' % (t, want[t], got[t], got[t] - want[t]))
            check(all(abs(want[t] - got[t]) <= max(0.02, 1e-4 * abs(want[t])) for t in TERMS), '%s: every term as in GROMACS' % name)
            if gmx:
                check(all(abs(want[t] - stored[name][t]) <= max(0.02, 1e-4 * abs(want[t])) for t in TERMS),
                      '%s: GROMACS gives the stored numbers' % name, want)
                ref = gromacsForces(gmx, where)
                # The force of a site is on its three beads in GROMACS' file, on the site in LAMMPS'.
                free = [not made.atomtype(made.ff.molecules[n], i)[3] for n, count in made.ff.system for _ in range(count)
                        for i in range(len(made.ff.molecules[n].atoms))]
                off = max(math.dist(a, b) for a, b, f in zip(ref, forces, free) if f)
                size = math.sqrt(sum(v * v for a, f in zip(ref, free) if f for v in a) / sum(free))
                print('      %-12s largest difference %.3f, root mean square force %.1f kJ/mol/nm' % ('force', off, size))
                check(off < 2e-3 * size, '%s: the forces on the free beads' % name, off)
    finally:
        shutil.rmtree(str(top), ignore_errors=True)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
