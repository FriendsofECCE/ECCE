#!/usr/bin/env python3
"""LAMMPS' part of the job script; gensub calls job() for the code LAMMPS."""

# LAMMPS echoes each command it reaches, and leaves no closing line after quit.
NORMAL_END = '^quit'
# A minimisation that ran out of steps still ends normally.
NOT_CONVERGED = ('Stopping criterion = max iterations', 'Stopping criterion = max force evaluations')


def job(gensub):
    lmp = gensub.config[gensub.v['lccode']]
    if lmp == '':
        gensub.fail('Path for LAMMPS not found\n')
    text = gensub.pathVar('lmp', lmp, 'ECCE_LAMMPS')
    # The data file follows the commands in the one deck ECCE keeps.
    text += gensub.t(
        'echo "Using LAMMPS path: $lmp" >> @logfile@\n'
        '\n@CC@ The atoms are the part of the input between the ecce-data lines\n'
        "sed -n '/^# ecce-data begin$/,/^# ecce-data end$/p' @inFile@ | sed '1d;$d' > lammps.data\n")
    command = gensub.userCmd('lammpscommand')
    if command != '':
        return text + command + '\n'
    ranks, threads = int(gensub.v['mpiRanks']), int(gensub.v['threads'])
    run = '"$lmp"'
    if ranks > 1:
        run = 'mpirun -np @mpiRanks@ ' + run
        # One thread per rank unless the launch or the user's setup says more.
        text += 'OMP_NUM_THREADS=${OMP_NUM_THREADS:-1}; export OMP_NUM_THREADS\n'
    if threads > 1:
        run += ' -sf omp -pk omp @threads@'
    return text + gensub.t(run + ' -in @inFile@ -log @outFile@ -screen none >> @logfile@ 2>&1 < /dev/null\n')
