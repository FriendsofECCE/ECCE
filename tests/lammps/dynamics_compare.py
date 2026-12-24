#!/usr/bin/env python3
"""Dynamics with constraints in GROMACS and in LAMMPS, from the same start (#1482).

    dynamics_compare.py run DIR [--water tip3p|tip4pew] [--ps 250] [--cores 2]
    dynamics_compare.py report DIR

Not a ctest: an hour or two.  Trp-cage (AMBER99SB-ILDN) in a full box of about a
thousand waters, 300 K, 1 bar, 2 fs, bonds with hydrogen and water rigid. GROMACS
minimises and equilibrates; from that structure GROMACS and the deck of
ai.lammps run one after the other, each with 50 ps before the counted part.
"report" gives means with the standard error of ten blocks.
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
    gromacs(folder, 'gromacs', 'settle.gro', mdp(settle + steps, continuation='yes'), cores)
    do(folder / 'lammps', 'mpirun', '-np', cores, 'lmp', '-in', 'lammps.lmpin', '-log', 'log.lammps', '-screen', 'none')


def blocks(values):
    """The mean and the standard error of BLOCKS blocks."""
    n = len(values) // BLOCKS
    means = [sum(values[i * n:(i + 1) * n]) / n for i in range(BLOCKS)]
    mean = sum(means) / BLOCKS
    return mean, math.sqrt(sum((m - mean) ** 2 for m in means) / (BLOCKS - 1) / BLOCKS)


def report(folder):
    names = [q[0] for q in QUANTITIES]
    do(folder, 'gmx', 'energy', '-f', 'gromacs.edr', '-o', 'gromacs.xvg', input='\n'.join(n.replace(' ', '-') for n in names) + '\n\n')
    rows = (folder / 'gromacs.xvg').read_text().splitlines()
    order = [re.search('"(.*)"', r).group(1) for r in rows if re.match(r'@ s\d+ legend', r)]
    theirs = [dict(zip(['time'] + order, map(float, r.split()))) for r in rows if r[:1] not in '@#']
    theirs = [r for r in theirs if r['time'] > SETTLING]
    ours = thermo((folder / 'lammps/log.lammps').read_text())[-len(theirs):]
    do(folder, 'sh', '-c', 'gmx dump -s gromacs.tpr 2> dump.err | grep nrdf > nrdf.txt')
    freedom = float((folder / 'nrdf.txt').read_text().split()[-1])
    mine = 2 * ours[-1]['KinEng'] / (0.0019872067 * ours[-1]['Temp'])
    print('%d and %d points; degrees of freedom: GROMACS %.0f, LAMMPS %.0f' % (len(theirs), len(ours), freedom, mine))
    print('%-12s %22s %22s %12s' % ('', 'GROMACS', 'LAMMPS', 'difference'))
    for name, column, factor, unit in QUANTITIES:
        (a, da), (b, db) = blocks([r[name] for r in theirs]), blocks([factor * r[column] for r in ours])
        apart = (b - a) / math.hypot(da, db)
        print('%-12s %12.2f +- %6.2f %12.2f +- %6.2f %9.2f %s, %.1f standard errors' % (name, a, da, b, db, b - a, unit, apart))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('what', choices=('run', 'report'))
    parser.add_argument('folder', type=Path)
    parser.add_argument('--water', default='tip3p', choices=('tip3p', 'tip4pew'))
    parser.add_argument('--ps', type=float, default=250)
    parser.add_argument('--cores', type=int, default=2)
    args = parser.parse_args()
    folder = args.folder.resolve()
    if args.what == 'run':
        run(folder, args.water, args.ps, args.cores)
    report(folder)


if __name__ == '__main__':
    main()
