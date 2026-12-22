#!/usr/bin/env python3
"""LAMMPS' part of the job script; gensub calls job() for the code LAMMPS."""
import os

# LAMMPS echoes each command it reaches, and leaves no closing line after quit.
NORMAL_END = '^quit'
# A minimisation that ran out of steps still ends normally.
NOT_CONVERGED = ('Stopping criterion = max iterations', 'Stopping criterion = max force evaluations')


# At most 101 frames are read back, every n-th and the last; the whole
# trajectory stays in the run directory.  The exit status is LAMMPS' own.
FRAMES = """lmpStatus=$?
if [ -s lammps.lammpstrj ]; then
  frames=$(grep -c '^ITEM: TIMESTEP' lammps.lammpstrj)
  awk -v n="$frames" 'BEGIN { every = n > 101 ? int((n - 2) / 100) + 1 : 1 }
    /^ITEM: TIMESTEP/ { i++; keep = (i - 1) % every == 0 || i == n }
    keep' lammps.lammpstrj > ecce-parse-traj.txt
fi
"""

# Speed Distribution and Displacement, as in the GROMACS and ECCE-MD jobs. The
# description needs Python on the host; without it, or without ECCE's
# mdanalysis, a line is logged. Nothing here changes the status of the job.
ANALYSIS = """if [ "$lmpStatus" -eq 0 ] && [ -s lammps.lammpstrj ] && grep -q '^run ' @inFile@; then
  [ -x "$mda" ] || mda=$(command -v ecce-mdanalysis 2>/dev/null)
  if [ -z "$mda" ] || [ ! -x "$mda" ]; then
    echo "MD analysis skipped: ECCE's mdanalysis is not installed on this host" >> @logfile@
  elif python3 ecce_mdsystem.py @inFile@ > ecce.mdsystem 2> ecce_md.out &&
       "$mda" --system ecce.mdsystem --traj lammps.lammpstrj --out ecce-parse-md.txt > ecce_md.out 2>&1; then
    [ ! -s ecce-parse-md.txt ] || echo "MD analysis: ecce-parse-md.txt written" >> @logfile@
  else
    echo "MD analysis failed: $(tail -n 1 ecce_md.out)" >> @logfile@
    rm -f ecce-parse-md.txt
  fi
fi
"""


def analysis(gensub):
    with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'lammps_mdsystem.py')) as handle:
        script = handle.read()
    return ("cat > ecce_mdsystem.py <<'ECCE_MDSYSTEM'\n" + script + 'ECCE_MDSYSTEM\n'
            + gensub.pathVar('mda', gensub.v['ecceHome'] + '/bin/mdanalysis', 'ECCE_MDANALYSIS')
            + gensub.t(ANALYSIS) + '(exit "$lmpStatus")\n')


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
    text += 'rm -f lammps.lammpstrj ecce-parse-traj.txt ecce-parse-md.txt\n'
    command = gensub.userCmd('lammpscommand')
    if command != '':
        return text + command + '\n' + FRAMES + analysis(gensub)
    ranks, threads = int(gensub.v['mpiRanks']), int(gensub.v['threads'])
    run = '"$lmp"'
    if ranks > 1:
        run = 'mpirun -np @mpiRanks@ ' + run
        # One thread per rank unless the launch or the user's setup says more.
        text += 'OMP_NUM_THREADS=${OMP_NUM_THREADS:-1}; export OMP_NUM_THREADS\n'
    if threads > 1:
        run += ' -sf omp -pk omp @threads@'
    return text + gensub.t(run + ' -in @inFile@ -log @outFile@ -screen none >> @logfile@ 2>&1 < /dev/null\n') + FRAMES + analysis(gensub)
