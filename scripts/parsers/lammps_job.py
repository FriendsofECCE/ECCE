#!/usr/bin/env python3
"""LAMMPS' part of the job script; gensub calls job() for the code LAMMPS."""
import os

import live_frames

# LAMMPS echoes each command it reaches, and leaves no closing line after quit.
NORMAL_END = '^quit'
# A minimisation that ran out of steps still ends normally.  Before dynamics it
# only prepares the start, so there it is noted in the job's log and no more.
LAST = 'Stopping criterion = |^run '
NOT_CONVERGED = (('Stopping criterion = max iterations', None, LAST), ('Stopping criterion = max force evaluations', None, LAST))


# At most 101 frames are read back, every n-th and the last; the whole
# trajectory stays in the run directory.  A dump counts steps, so the time step
# (ps) goes first, if the input has one constant step in physical units.  The exit status is LAMMPS' own.
# The thermo table of ai.lammps has 21 columns (15 before the pressure tensor).
TIMESTEP = """ecceTimeStep() {
  awk 'FNR != NR && NF != 15 && NF != 21 { next }
    $1 == "units" { ps = $2 == "real" ? 0.001 : $2 == "metal" ? 1 : 0; unit = ps }
    $1 == "timestep" { n++; ps *= $2 }
    $1 == "run" { run = 1 }
    $1 == "reset_timestep" && $2 == 0 && $3 == "time" && !run { off = 0; next }
    $1 == "minimize" { off = 1 }
    $1 == "reset_timestep" { ps = 0 }
    # The first row of the table: a continued run has steps and a time behind it.
    FNR != NR && !row && $1 ~ /^[0-9]+$/ { row = 1; step0 = $1; time0 = $2 }
    END { if (run && n == 1 && !off && ps > 0) printf "ECCE-TRAJ timestep %.10g %.10g\\n", ps, time0 * unit - step0 * ps }' @inFile@ @outFile@
  # Bonds form and break in such a run: each frame gets its own.
  awk '$1 == "pair_style" && $2 ~ /^reax/ { print "ECCE-TRAJ reactive"; exit }' @inFile@
}
"""

FRAMES = """lmpStatus=$?
if grep -q '^ecce-elastic ' @outFile@; then
  grep -E '^(units|# ecce-elastic|ecce-elastic) ' @outFile@ > ecce-parse-elastic.txt
fi
if grep -q '^ecce-heatprofile ' @outFile@; then
  grep -E '^(units|# ecce-heat|ecce-heatprofile) ' @outFile@ > ecce-parse-heat.txt
fi
if [ -s lammps.lammpstrj ]; then
  ecceTimeStep > ecce-parse-traj.txt
  frames=$(grep -c '^ITEM: TIMESTEP' lammps.lammpstrj)
  awk -v n="$frames" 'BEGIN { every = n > 101 ? int((n - 2) / 100) + 1 : 1 }
    /^ITEM: TIMESTEP/ { i++; keep = (i - 1) % every == 0 || i == n }
    keep' lammps.lammpstrj > ecce-frames.txt
  # The bonds LAMMPS found at the steps kept, each pair once, before the frames.
  [ -s lammps.bonds ] && awk 'FNR == NR { if (time) { kept[$1] = 1; time = 0 }; if (/^ITEM: TIMESTEP/) time = 1; next }
    /^# Timestep/ { on = $3 in kept; if (on) print "ECCE-TRAJ bonds", $3; next }
    on && !/^#/ && NF { for (k = 4; k <= 3 + $3; k++) if ($k > $1) print $1, $k }' ecce-frames.txt lammps.bonds >> ecce-parse-traj.txt
  cat ecce-frames.txt >> ecce-parse-traj.txt
  rm -f ecce-frames.txt
fi
"""

# Speed Distribution and Displacement, as in the GROMACS and ECCE-MD jobs. The
# analyses take the production stage only. The
# description needs Python on the host; without it, or without ECCE's
# mdanalysis, a line is logged. Nothing here changes the status of the job.
ANALYSIS = r"""if [ "$lmpStatus" -eq 0 ] && [ -s lammps.lammpstrj ] && grep -q '^run ' @inFile@; then
  [ -x "$mda" ] || mda=$(command -v ecce-mdanalysis 2>/dev/null)
  traj=lammps.lammpstrj
  first=$(sed -n 's/^# ecce-stage production from step \([0-9]*\).*/\1/p' @inFile@)
  if [ -n "$first" ]; then
    traj=lammps-production.lammpstrj
    awk -v first="$first" '/^ITEM: TIMESTEP/ { head = $0; getline; on = $1 >= first; if (on) print head } on' lammps.lammpstrj > "$traj"
  fi
  if [ -z "$mda" ] || [ ! -x "$mda" ]; then
    echo "MD analysis skipped: ECCE's mdanalysis is not installed on this host" >> @logfile@
  elif python3 ecce_mdsystem.py @inFile@ > ecce.mdsystem 2> ecce_md.out &&
       "$mda" --system ecce.mdsystem --traj "$traj" --out ecce-parse-md.txt > ecce_md.out 2>&1; then
    [ ! -s ecce-parse-md.txt ] || echo "MD analysis: ecce-parse-md.txt written" >> @logfile@
  else
    echo "MD analysis failed: $(tail -n 1 ecce_md.out)" >> @logfile@
    rm -f ecce-parse-md.txt
  fi
  rm -f lammps-production.lammpstrj
fi
"""


def analysis(gensub):
    with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'lammps_mdsystem.py')) as handle:
        script = handle.read()
    return ("cat > ecce_mdsystem.py <<'ECCE_MDSYSTEM'\n" + script + 'ECCE_MDSYSTEM\n'
            + gensub.pathVar('mda', gensub.v['ecceHome'] + '/bin/mdanalysis', 'ECCE_MDANALYSIS')
            + gensub.t(ANALYSIS) + '(exit "$lmpStatus")\n')


# The potential files a deck names (MEAM has two, an EAM alloy can have one for
# each element) and the torsion maps of fix cmap and tables of angles: from the deck itself, else from LAMMPS' own folder.  LAMMPS
# would look only in LAMMPS_POTENTIALS, which is seldom set.
POTENTIAL = r"""potentials=$(awk '$1 == "pair_style" && $2 == "mliap" { exit }   # only elements follow
  $1 == "fix" && $4 == "cmap" { print $5 }
  $1 ~ /^(angle|dihedral)_coeff$/ { for (i = 3; i <= 4; i++) if ($i == "lammps.tables" && !seen[$i]++) print $i }
  $1 == "pair_coeff" && $4 != "zbl" && $4 !~ /^(lj|coul|tip4p|harmonic)\// {
  for (i = $4 == "snap" ? 5 : 4; i <= NF && $i !~ /^#/; i++)
    if ($i !~ /[.]pt$/ && $i ~ /^[A-Za-z]/ && (i == 4 || $i ~ /[.]/) && !seen[$i]++) print $i }' @inFile@)
lmpMissing=""
for potential in $potentials; do
  rm -f "./$potential"
  if grep -F -x "# ecce-file begin $potential" @inFile@ > /dev/null; then
    awk -v first="# ecce-file begin $potential" '$0 == "# ecce-file end" { on = 0 }
      on; $0 == first { on = 1 }' @inFile@ > "./$potential"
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
done
"""

# A machine-learned potential: the model of the user's on this machine, and
# whether this LAMMPS has the pair style.  An empty list (a wrapper that does not
# answer -h) stops nothing.
LEARNED = r"""lmpModel=$(sed -n 's/^# ecce-model //p' @inFile@ | head -n 1)
if [ -n "$lmpModel" ]; then
  lmpName=${lmpModel%% *}; lmpModel=${lmpModel#* }
  case "$lmpModel" in "~/"*) lmpModel="$HOME/${lmpModel#??}" ;; esac
  if [ -f "$lmpModel" ]; then
    [ "$lmpModel" -ef "./$lmpName" ] || ln -sf "$lmpModel" "./$lmpName"
  else
    lmpMissing="ERROR: ECCE: the MACE model $lmpModel is not on this machine. Copy it here, or name its place on this machine in Theory Details."
  fi
fi
lmpStyle=$(awk '$1 == "pair_style" { for (i = 2; i <= NF; i++) if ($i ~ /^(snap|pace|mliap|mace)$/) { print $i; exit } }' @inFile@)
if [ -n "$lmpStyle" ]; then
  lmpHas=$("$lmp" -h 2>/dev/null < /dev/null | awk '/^\* / { on = /^\* Pair styles/ } on')
  if [ -n "$lmpHas" ] && ! echo "$lmpHas" | tr -s ' ' '\n' | grep -F -x "$lmpStyle" > /dev/null; then
    case "$lmpStyle" in
      snap) lmpNeeds="the package ML-SNAP (LAMMPS from conda-forge has it, Debian's has not)" ;;
      pace) lmpNeeds="the package ML-PACE (LAMMPS from conda-forge has it, Debian's has not)" ;;
      mliap) lmpNeeds="the packages ML-IAP, PYTHON and KOKKOS, and mace-torch in its Python" ;;
      mace) lmpNeeds="the package ML-MACE, which only the LAMMPS of the MACE authors has" ;;
    esac
    lmpMissing="ERROR: ECCE: the LAMMPS on this machine ($lmp) cannot use this machine-learned potential; it lacks the pair style $lmpStyle. Install or build one with $lmpNeeds, and register it under Machines."
  fi
fi
"""

# The state a run continues from: the file named in the deck, or the last restart
# file of the folder named there.  Copied first: the folder may be this one.
# restart.end is the last whenever it is there; times can be equal (short runs, copies).
RESUME = r"""lmpFrom=$(sed -n 's/^# ecce-restart-from //p' @inFile@ | head -n 1)
if [ -n "$lmpFrom" ]; then
  case "$lmpFrom" in "~/"*) lmpFrom="$HOME/${lmpFrom#??}" ;; esac
  if [ -f "$lmpFrom/lammps.restart.end" ]; then
    lmpFrom=$lmpFrom/lammps.restart.end
  elif [ -d "$lmpFrom" ]; then
    lmpFrom=$(ls -t "$lmpFrom"/lammps.restart.* 2>/dev/null | head -n 1)
  fi
  rm -f lammps.continue
  if [ -n "$lmpFrom" ] && [ -f "$lmpFrom" ]; then
    cp "$lmpFrom" lammps.continue
    echo "Continuing from $lmpFrom" >> @logfile@
  else
    lmpMissing="ERROR: ECCE: there is no restart file to continue from. Name a folder of this machine with lammps.restart files, or one such file."
  fi
fi
rm -f lammps.restart.*
"""

# LAMMPS names the package a style needs; what to do about it is added.
PACKAGE = r"""lmpStatus=$?
lmpPackage=$(sed -n 's/^ERROR: .* is part of the \([A-Z0-9-]*\) package which is not enabled.*/\1/p' @outFile@ 2>/dev/null | head -n 1)
if [ -n "$lmpPackage" ]; then
  echo "ECCE: the LAMMPS on this machine ($lmp) was built without the $lmpPackage package, which this calculation needs. Install or build one with -D PKG_$lmpPackage=yes and register it under Machines." | tee -a @outFile@ >> @logfile@
fi
(exit "$lmpStatus")
"""


# The frames of the running job (#752). The table's first row, which has the
# time a continued run starts at, comes just behind the first frame.
LIVE = dict(
    file='lammps.lammpstrj', countLine=4, extra=9, head='ecceTimeStep',
    ready="""awk '$1 == "dump" { d = 1 } d && $1 == "Step" { s = 1; next } s && $1 ~ /^[0-9]+$/ { ok = 1; exit } END { exit !ok }' @outFile@""",
    planned="""awk '$1 == "dump" { every = $5 } every && $1 == "run" { n += $2 } every && $1 == "minimize" { n += $4 }
  END { printf "%d\\n", every ? n / every + 1 : 0 }' @inFile@""")


# The accelerator options depend on how LAMMPS was built, which only the program
# can tell.  KOKKOS first: it also runs ReaxFF and the constraints on the GPU.
GPU = r"""
lmpApi=`"$lmp" -h 2>/dev/null | grep 'package API'`
case "$lmpApi" in
  *KOKKOS*CUDA*|*KOKKOS*HIP*|*KOKKOS*SYCL*) lmpGpu='-k on g @gpus@ -sf kk' ;;
  *"GPU package API"*) lmpGpu='-sf gpu -pk gpu @gpus@' ;;
  *) lmpGpu=
     lmpMissing="ERROR: GPUs were asked for, but the LAMMPS program $lmp has no GPU support. Set GPUs to 0 in the Launcher, or name a LAMMPS built for GPUs in Register Machines, Codes tab." ;;
esac
echo "LAMMPS GPU options: $lmpGpu" >> @logfile@
echo "CUDA_VISIBLE_DEVICES=$CUDA_VISIBLE_DEVICES" >> @logfile@
"""


def guarded(gensub, run):
    """RUN, or the message about the potential file that is not there."""
    run = gensub.t(TIMESTEP + live_frames.loop(**LIVE)) + run + live_frames.STOP
    return gensub.t('if [ -n "$lmpMissing" ]; then\n  echo "$lmpMissing" | tee @outFile@ >> @logfile@\n  (exit 1)\nelse\n') + \
        run + 'fi\n' + gensub.t(PACKAGE + FRAMES)


def job(gensub):
    lmp = gensub.gpuBuild() or gensub.config[gensub.v['lccode']]
    if lmp == '':
        gensub.fail('Path for LAMMPS not found\n')
    text = gensub.pathVar('lmp', lmp, 'ECCE_LAMMPS')
    # The data file follows the commands in the one deck ECCE keeps.
    text += gensub.t(
        'echo "Using LAMMPS path: $lmp" >> @logfile@\n'
        '\n@CC@ The atoms are the part of the input between the ecce-data lines\n'
        "sed -n '/^# ecce-data begin$/,/^# ecce-data end$/p' @inFile@ | sed '1d;$d' > lammps.data\n")
    text += 'rm -f lammps.lammpstrj ecce-parse-traj.txt ecce-parse-md.txt lammps.species lammps.bonds lammps.stretch ecce-parse-elastic.txt ecce-parse-heat.txt\n'
    text += gensub.t(POTENTIAL) + gensub.t(LEARNED) + gensub.t(RESUME)
    command = gensub.userCmd('lammpscommand')
    if command != '':
        return text + guarded(gensub, command + '\n') + analysis(gensub)
    ranks, threads = int(gensub.v['mpiRanks']), int(gensub.v['threads'])
    run = '"$lmp"'
    if ranks > 1:
        run = 'mpirun -np @mpiRanks@ ' + run
        # One thread per rank unless the launch or the user's setup says more.
        text += 'OMP_NUM_THREADS=${OMP_NUM_THREADS:-1}; export OMP_NUM_THREADS\n'
    if gensub.v['gpus']:
        text += gensub.t(GPU)
        run += ' $lmpGpu'
    elif threads > 1:
        run += ' -sf omp -pk omp @threads@'
    return text + guarded(gensub, gensub.t(
        run + ' -in @inFile@ -log @outFile@ -screen none >> @logfile@ 2>&1 < /dev/null\n')) + analysis(gensub)
