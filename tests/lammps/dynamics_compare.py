#!/usr/bin/env python3
"""Dynamics with constraints in GROMACS and in LAMMPS, from the same start (#1482).

    dynamics_compare.py run DIR [--water tip3p|tip4pew] [--ps 250] [--cores 2]
    dynamics_compare.py report DIR
    dynamics_compare.py frames DIR

Not a ctest: an hour or two.  Trp-cage (AMBER99SB-ILDN) in a full box of about a
thousand waters, 300 K, 1 bar, 2 fs, bonds with hydrogen and water rigid. GROMACS
minimises and equilibrates; from that structure GROMACS and the deck of
ai.lammps run one after the other, each with 50 ps before the counted part.
"report" gives means with the standard error of ten blocks.

GROMACS runs twice, because the two programs measure the temperature differently:
its leap-frog takes the kinetic energy at half steps, LAMMPS at whole steps, where it
is lower by a term in the square of the time step. Held at the same number, LAMMPS is
therefore slightly warmer in its positions. "md-vv" measures as LAMMPS does.
"frames" takes 20 frames of each program through both, term by term, and gives the
temperature of LAMMPS both ways.
"""
import argparse
import math
import os
import re
import subprocess
import sys
from pathlib import Path

from systems import REPO, dataSection, deck, thermo

KJ = 4.184
CUTOFF, STEP, BLOCKS, SETTLING = 0.9, 0.002, 10, 50
PDB = REPO / 'data/client/examples/computational/gromacs/gromacs-trpcage/1-prepare/1l2y.pdb'
QUANTITIES = (('Temperature', 'Temp', 1, 'K'), ('Density', 'Density', 1000, 'kg/m3'), ('Potential', 'PotEng', KJ, 'kJ/mol'),
              ('Kinetic En.', 'KinEng', KJ, 'kJ/mol'), ('Pressure', 'Press', 1.01325, 'bar'))


def mdp(steps, **more):
    # ai.lammps cuts plainly at the cutoff and corrects energy and pressure for the tail.
    values = {'integrator': 'md', 'dt': STEP, 'nsteps': steps, 'nstenergy': 50, 'nstcalcenergy': 50, 'cutoff-scheme': 'Verlet',
              'verlet-buffer-tolerance': 0.001, 'rvdw': CUTOFF, 'rcoulomb': CUTOFF, 'vdwtype': 'Cut-off', 'vdw-modifier': 'None',
              'coulombtype': 'PME', 'coulomb-modifier': 'None', 'fourierspacing': 0.1, 'DispCorr': 'EnerPres',
              'constraints': 'h-bonds', 'lincs-order': 6, 'lincs-iter': 2, 'tcoupl': 'v-rescale', 'tc-grps': 'System', 'tau-t': 0.5, 'ref-t': 300,
              'pcoupl': 'C-rescale', 'tau-p': 2, 'ref-p': 1, 'compressibility': 4.5e-5}
    values.update(more)
    return ''.join('%s = %s\n' % item for item in values.items())


def do(folder, *words, **more):
    env = dict(os.environ, GMX_MAXBACKUP='-1', OMP_NUM_THREADS='1')
    if words[0] == 'gmx':
        del env['OMP_NUM_THREADS']     # mdrun refuses a value other than its -ntomp
    with open(str(folder / 'commands.log'), 'a') as log:
        subprocess.run([str(w) for w in words], cwd=str(folder), env=env, stdout=log, stderr=subprocess.STDOUT, check=True,
                       universal_newlines=True, **more)


def gromacs(folder, name, start, settings, cores):
    (folder / (name + '.mdp')).write_text(settings)
    do(folder, 'gmx', 'grompp', '-f', name + '.mdp', '-c', start, '-p', 'topol.top', '-o', name + '.tpr', '-maxwarn', '3')
    do(folder, 'gmx', 'mdrun', '-deffnm', name, '-ntmpi', '1', '-ntomp', cores, '-nb', 'cpu')


def velocityVerlet(folder, steps, cores):
    gromacs(folder, 'gromacs-vv', 'settle.gro', mdp(steps, continuation='yes', integrator='md-vv', nstxout=2500), cores)


def run(folder, water, ps, cores):
    folder.mkdir(parents=True)
    steps = round(ps / STEP)
    settle = round(SETTLING / STEP)
    model = PDB.read_text().split('ENDMDL')[0].splitlines()
    (folder / 'in.pdb').write_text('\n'.join(r for r in model if r.startswith('ATOM')) + '\nTER\nEND\n')
    do(folder, 'gmx', 'pdb2gmx', '-f', 'in.pdb', '-ff', 'amber99sb-ildn', '-water', 'select' if water == 'tip4pew' else water, '-ignh', '-o', 'dry.gro',
       input='3\n')     # -water has no word for tip4pew: its number in watermodels.dat
    do(folder, 'gmx', 'editconf', '-f', 'dry.gro', '-o', 'box.gro', '-c', '-box', '3.3', '3.3', '3.3')
    do(folder, 'gmx', 'solvate', '-cp', 'box.gro', '-cs', 'tip4p.gro' if water.startswith('tip4p') else 'spc216.gro', '-p', 'topol.top',
       '-o', 'wet.gro')
    (folder / 'ion.mdp').write_text(mdp(0))
    do(folder, 'gmx', 'grompp', '-f', 'ion.mdp', '-c', 'wet.gro', '-p', 'topol.top', '-o', 'ion.tpr', '-maxwarn', '3')
    do(folder, 'gmx', 'genion', '-s', 'ion.tpr', '-p', 'topol.top', '-o', 'start.gro', '-neutral', '-pname', 'NA', '-nname', 'CL', input='SOL\n')
    gromacs(folder, 'min', 'start.gro', mdp(2000, integrator='steep', emtol=200, tcoupl='no', pcoupl='no', constraints='none'), cores)
    gromacs(folder, 'settle', 'min.gro', mdp(settle, **{'gen-vel': 'yes', 'gen-temp': 300, 'gen-seed': 7}), cores)
    # The folder ECCE is given: a topology and one structure.
    given = folder / 'given'
    given.mkdir()
    for name in ['topol.top', 'posre.itp']:
        (given / name).write_text((folder / name).read_text())
    (given / 'confout.gro').write_text((folder / 'settle.gro').read_text())
    text, err = deck(folder / 'lammps', [('O', [0, 0, 0])], None, 'Molecular Dynamics', theory='Molecular', PreparedSystem=given,
                     Ensemble='NPT', Temperature=300, Pressure=1, TimeStep=2, Steps=steps, ThermoEvery=50, Cutoff=10 * CUTOFF,
                     StageMinimise=0, StageEquilibrate=1, EquilibrationSteps=settle)
    if not text:
        sys.exit(err)
    (folder / 'lammps/lammps.lmpin').write_text(text)
    (folder / 'lammps/lammps.data').write_text(dataSection(text))
    gromacs(folder, 'gromacs', 'settle.gro', mdp(settle + steps, continuation='yes', nstxout=2500), cores)
    velocityVerlet(folder, settle + steps, cores)
    do(folder / 'lammps', 'mpirun', '-np', cores, 'lmp', '-in', 'lammps.lmpin', '-log', 'log.lammps', '-screen', 'none')


def blocks(values):
    """The mean and the standard error of BLOCKS blocks."""
    n = len(values) // BLOCKS
    means = [sum(values[i * n:(i + 1) * n]) / n for i in range(BLOCKS)]
    mean = sum(means) / BLOCKS
    return mean, math.sqrt(sum((m - mean) ** 2 for m in means) / (BLOCKS - 1) / BLOCKS)


def energies(folder, name):
    """Every term of an .edr file, a dictionary per point."""
    do(folder, 'gmx', 'energy', '-dp', '-f', name + '.edr', '-o', name + '.xvg', input=' '.join(map(str, range(1, 40))) + '\n0\n')
    rows = (folder / (name + '.xvg')).read_text().splitlines()
    order = [re.search('"(.*)"', r).group(1) for r in rows if re.match(r'@ s\d+ legend', r)]
    return [dict(zip(['time'] + order, map(float, r.split()))) for r in rows if r[:1] not in '@#']


def report(folder):
    names = [n for n in ('gromacs', 'gromacs-vv') if (folder / (n + '.edr')).exists()]
    theirs = [[r for r in energies(folder, n) if r['time'] > SETTLING] for n in names]
    ours = thermo((folder / 'lammps/log.lammps').read_text())[-len(theirs[0]):]
    do(folder, 'sh', '-c', 'gmx dump -s gromacs.tpr 2> dump.err | grep nrdf > nrdf.txt')
    freedom = float((folder / 'nrdf.txt').read_text().split()[-1])
    mine = 2 * ours[-1]['KinEng'] / (0.0019872067 * ours[-1]['Temp'])
    print('%d and %d points; degrees of freedom: GROMACS %.0f, LAMMPS %.0f' % (len(theirs[0]), len(ours), freedom, mine))
    for name, points in zip(names, theirs):
        print('%-12s %22s %22s %12s' % ('', 'GROMACS ' + {'gromacs': 'leap-frog'}.get(name, 'md-vv'), 'LAMMPS', 'difference'))
        for title, column, factor, unit in QUANTITIES:
            (a, da), (b, db) = blocks([r[title] for r in points]), blocks([factor * r[column] for r in ours])
            apart = (b - a) / math.hypot(da, db)
            print('%-12s %12.2f +- %6.2f %12.2f +- %6.2f %9.2f %s, %.1f standard errors' % (title, a, da, b, db, b - a, unit, apart))


def dumpFrames(path, count=0):
    """Frames of a LAMMPS dump: step, edges in A, rows of words; the last "count", ten apart."""
    kept, frame = [], None
    with open(str(path)) as lines:
        for line in lines:
            if line.startswith('ITEM: TIMESTEP'):
                frame = [int(next(lines)), [], []]
                next(lines)
                size = int(next(lines))
                next(lines)
                frame[1] = [float(b) - float(a) for a, b in (next(lines).split()[:2] for _ in range(3))]
                next(lines)
                rows = [next(lines) for _ in range(size)]
                kept.append((frame[0], frame[1], rows))
                kept = kept[-10 * count:]
    return [(step, edges, [r.split() for r in rows]) for step, edges, rows in (kept[9::10] if count else kept)]


def toGromacs(folder, frames):
    """The frames as a .trr for GROMACS, with the fourth site of the water put in."""
    names = [line[10:15].strip() for line in (folder / 'settle.gro').read_text().splitlines()[2:-1]]
    ratio = 0.0
    for line in (folder / 'lammps/lammps.lmpin').read_text().splitlines():
        if line.startswith('pair_style lj/cut/tip4p/long'):
            ratio = float(line.split()[6])
    with open(str(folder / 'frames.gro'), 'w') as out:
        for step, edges, rows in frames:
            sites, rows = [], iter(rows)
            for name in names:
                if name == 'MW':
                    o, h, k = sites[-3:]
                    middle = [(p + q) / 2 - c for c, p, q in zip(o, h, k)]
                    far = ratio / 10 / math.sqrt(sum(c * c for c in middle))
                    sites.append([c + far * m for c, m in zip(o, middle)])
                else:
                    sites.append([float(w) / 10 for w in next(rows)[3:6]])
            out.write('frame t= %g\n%d\n' % (step * STEP, len(names)))
            for i, (name, site) in enumerate(zip(names, sites)):
                out.write('%5d%-5s%5s%5d' % (1, 'X', name, (i + 1) % 100000) + '%13.7f%13.7f%13.7f\n' % tuple(site))
            out.write(' '.join('%.8f' % (e / 10) for e in edges) + '\n')
    do(folder, 'gmx', 'trjconv', '-f', 'frames.gro', '-s', 'gromacs.tpr', '-o', 'frames.trr', input='0\n')


def toLammps(folder, source):
    """The last 20 frames of a GROMACS run as a dump for LAMMPS."""
    # gmx dump, as a .gro from trjconv has three decimals only.
    do(folder, 'sh', '-c', 'gmx dump -f %s.trr 2> dump.err > theirs.txt' % source)
    names = [line[10:15].strip() for line in (folder / 'settle.gro').read_text().splitlines()[2:-1]]
    kept, part = [], ''
    for line in (folder / 'theirs.txt').read_text().splitlines():
        if ' frame ' in line:
            kept.append(([], []))
        elif re.match(r' +(box|x|v|f) \(', line):
            part = line.split()[0]
        elif part in ('box', 'x') and '={' in line:
            kept[-1][part == 'x'].append([10 * float(w) for w in line.split('{')[1].strip('} ').split(',')])
    with open(str(folder / 'theirs.dump'), 'w') as out:
        for number, (box, sites) in enumerate(kept[-20:]):
            sites = [s for s, name in zip(sites, names) if name != 'MW']
            out.write('ITEM: TIMESTEP\n%d\nITEM: NUMBER OF ATOMS\n%d\nITEM: BOX BOUNDS pp pp pp\n' % (number, len(sites)))
            out.writelines('0 %.7f\n' % box[i][i] for i in range(3))
            out.write('ITEM: ATOMS id x y z\n')
            out.writelines('%d %.6f %.6f %.6f\n' % (i + 1, *site) for i, site in enumerate(sites))


def lammps(folder, name, style, *commands):
    """The deck of ECCE up to its first run, with other commands after it; the thermo rows."""
    text = (folder / 'lammps/lammps.lmpin').read_text()
    text = text[:text.index('fix integrate')]
    text = re.sub('(?m)^(thermo_style|velocity|dump|dump_modify) .*\n', '', text) + 'thermo_style custom ' + style + '\n'
    (folder / 'lammps' / (name + '.in')).write_text(text + 'thermo_modify format float %.10g\n' + '\n'.join(commands) + '\n')
    do(folder / 'lammps', 'lmp', '-in', name + '.in', '-log', name + '.log', '-screen', 'none')
    return thermo((folder / 'lammps' / (name + '.log')).read_text())


def frames(folder):
    source = 'gromacs-vv' if (folder / 'gromacs-vv.trr').exists() else 'gromacs'
    mine = dumpFrames(folder / 'lammps/lammps.lammpstrj', 20)
    toGromacs(folder, mine)
    toLammps(folder, source)
    (folder / 'lammps/frames.dump').write_text(''.join(
        'ITEM: TIMESTEP\n%d\nITEM: NUMBER OF ATOMS\n%d\nITEM: BOX BOUNDS pp pp pp\n%sITEM: ATOMS id x y z\n%s'
        % (i, len(rows), ''.join('0 %.8f\n' % e for e in edges), ''.join(' '.join([r[0]] + r[3:6]) + '\n' for r in rows))
        for i, (step, edges, rows) in enumerate(mine)))
    told = {r['Step']: KJ * r['PotEng'] for r in thermo((folder / 'lammps/log.lammps').read_text())}
    do(folder, 'gmx', 'trjconv', '-f', source + '.trr', '-s', source + '.tpr', '-o', 'theirs.trr', input='0\n')
    for title, trr, dump in (('LAMMPS', 'frames', 'frames.dump'), ('GROMACS', 'theirs', '../theirs.dump')):
        name = 'rerun-' + trr
        do(folder, 'gmx', 'mdrun', '-s', 'gromacs.tpr', '-rerun', trr + '.trr', '-deffnm', name, '-ntmpi', '1', '-ntomp', '1', '-nb', 'cpu')
        a = energies(folder, name)[-20:]
        b = lammps(folder, name, 'step pe ebond eangle edihed eimp evdwl ecoul elong', 'thermo 1', 'rerun %s dump x y z box yes' % dump)
        print('%d and %d frames of %s, mean in kJ/mol: GROMACS, LAMMPS, difference, largest difference' % (len(a), len(b), title))
        for term, theirs, ours in (
                ('bonds, angles', ('Bond', 'Angle'), ('E_bond', 'E_angle')),
                ('torsions', ('Proper Dih.', 'Improper Dih.', 'Per. Imp. Dih.'), ('E_dihed', 'E_impro')),
                ('van der Waals', ('LJ-14', 'LJ (SR)', 'Disper. corr.'), ('E_vdwl',)),
                ('Coulomb', ('Coulomb-14', 'Coulomb (SR)', 'Coul. recip.'), ('E_coul', 'E_long')),
                ('Potential', ('Potential',), ('PotEng',))):
            x = [sum(r.get(k, 0) for k in theirs) for r in a]
            y = [KJ * sum(r[k] for k in ours) for r in b]
            apart = [q - p for p, q in zip(x, y)]
            print('%-14s %12.2f %12.2f %8.2f %8.2f' % (term, sum(x) / len(x), sum(y) / len(y), sum(apart) / len(apart), max(apart, key=abs)))
        if title == 'LAMMPS':
            print('potential in the log of the run less the same frame again: %.2f at most'
                  % max((told[m[0]] - KJ * r['PotEng'] for m, r in zip(mine, b)), key=abs))
    halves(folder, mine[-1][0])


def halves(folder, last):
    """The temperature of LAMMPS at whole steps, and at half steps from the displacement in a step."""
    data = (folder / 'lammps/lammps.data').read_text()
    masses = dict(re.findall(r'(?m)^(\d+) ([\d.]+)', data[data.index('Masses'):data.index('Pair Coeffs')]))
    rows = lammps(folder, 'halves', 'step temp ke', 'read_dump lammps.lammpstrj %d x y z vx vy vz box yes' % last, 'reset_timestep 0',
                  'fix integrate all nve', 'thermo 1', 'run 100', 'dump each all custom 1 halves.dump id type xu yu zu',
                  'dump_modify each sort id format float %.9f', 'run 1000')
    whole = {r['Step']: r for r in rows}
    before, sums = None, []
    for step, edges, atoms in dumpFrames(folder / 'lammps/halves.dump'):
        now = [(float(masses[r[1]]), [float(w) for w in r[2:]]) for r in atoms]
        if before:
            moved = sum(m * sum((p - q) ** 2 for p, q in zip(x, y)) for (m, x), (_, y) in zip(now, before))
            sums.append(moved / (1000 * STEP) ** 2 / 2 * 2390.05736)     # g/mol A2/fs2 to kcal/mol
        before = now
    kinetic = [whole[k]['KinEng'] for k in whole if k > 100]
    factor = rows[-1]['Temp'] / rows[-1]['KinEng']
    a, b = factor * sum(kinetic) / len(kinetic), factor * sum(sums) / len(sums)
    print('temperature of LAMMPS in one run of %d steps: whole steps %.2f K, half steps %.2f K, difference %.2f K' % (len(sums), a, b, b - a))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('what', choices=('run', 'report', 'frames'))
    parser.add_argument('folder', type=Path)
    parser.add_argument('--water', default='tip3p', choices=('tip3p', 'tip4pew'))
    parser.add_argument('--ps', type=float, default=250)
    parser.add_argument('--cores', type=int, default=2)
    args = parser.parse_args()
    folder = args.folder.resolve()
    if args.what == 'run':
        run(folder, args.water, args.ps, args.cores)
    (frames if args.what == 'frames' else report)(folder)


if __name__ == '__main__':
    main()
