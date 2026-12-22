#!/usr/bin/env python3
"""LAMMPS' part of the job script; gensub calls job() for the code LAMMPS."""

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
(exit "$lmpStatus")
"""


# The potential file a deck names: from the deck itself, else from LAMMPS' own
# folder.  LAMMPS would look only in LAMMPS_POTENTIALS, which is seldom set.
POTENTIAL = r"""potential=$(sed -n 's/^pair_coeff  *\* \* \([A-Za-z][^ ]*\) .*/\1/p' @inFile@ | head -n 1)
lmpMissing=""
if [ -n "$potential" ]; then
  rm -f "./$potential"
  if grep "^# ecce-file begin $potential\$" @inFile@ > /dev/null; then
    sed -n '/^# ecce-file begin /,/^# ecce-file end$/p' @inFile@ | sed '1d;$d' > "./$potential"
  else
    lmpDir=$(dirname "$(command -v "$lmp")")
    lmpPath="$LAMMPS_POTENTIALS:$lmpDir/../share/lammps/potentials:/usr/share/lammps/potentials:/usr/local/share/lammps/potentials"
    oldIFS=$IFS; IFS=:
    for d in $lmpPath; do
      if [ -n "$d" ] && [ -f "$d/$potential" ]; then cp "$d/$potential" "./$potential"; break; fi
    done
    IFS=$oldIFS
    [ -f "./$potential" ] || lmpMissing="ERROR: ECCE: the potential file $potential is not on this machine. Install LAMMPS' potentials (Debian: lammps-data) or set LAMMPS_POTENTIALS to their folder."
  fi
fi
"""

# LAMMPS names the package a style needs; what to do about it is added.
PACKAGE = r"""lmpStatus=$?
lmpPackage=$(sed -n 's/^ERROR: .* is part of the \([A-Z0-9-]*\) package which is not enabled.*/\1/p' @outFile@ 2>/dev/null | head -n 1)
if [ -n "$lmpPackage" ]; then
  echo "ECCE: the LAMMPS on this machine ($lmp) was built without the $lmpPackage package, which this calculation needs. Install or build one with -D PKG_$lmpPackage=yes and register it under Machines." | tee -a @outFile@ >> @logfile@
fi
(exit "$lmpStatus")
"""


def guarded(gensub, run):
    """RUN, or the message about the potential file that is not there."""
    return gensub.t('if [ -n "$lmpMissing" ]; then\n  echo "$lmpMissing" | tee @outFile@ >> @logfile@\n  (exit 1)\nelse\n') + \
        run + 'fi\n' + gensub.t(PACKAGE) + FRAMES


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
    text += 'rm -f lammps.lammpstrj ecce-parse-traj.txt lammps.species\n'
    text += gensub.t(POTENTIAL)
    command = gensub.userCmd('lammpscommand')
    if command != '':
        return text + guarded(gensub, command + '\n')
    ranks, threads = int(gensub.v['mpiRanks']), int(gensub.v['threads'])
    run = '"$lmp"'
    if ranks > 1:
        run = 'mpirun -np @mpiRanks@ ' + run
        # One thread per rank unless the launch or the user's setup says more.
        text += 'OMP_NUM_THREADS=${OMP_NUM_THREADS:-1}; export OMP_NUM_THREADS\n'
    if threads > 1:
        run += ' -sf omp -pk omp @threads@'
    return text + guarded(gensub, gensub.t(
        run + ' -in @inFile@ -log @outFile@ -screen none >> @logfile@ 2>&1 < /dev/null\n'))
