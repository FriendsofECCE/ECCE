#!/bin/sh
#  ECCE Submit Script
#  Generated <date> with ECCE Version <version>.
# 
#  Machine: goldhost
#  QueueManager: Slurm
#  Queue: debug
#  Code: ECCE-QM
#  Account: proj1
#  Wall Time: 0:30:00
#  # Nodes: 1
#  # TotalProcessors: 1
#  Run Directory: /qtest/run
#  Input File: ecceqm.qmin
#  Output File: ecceqm.qmout
#  Memory: 2000
# 
#  Config Files Used:
# <ECCE_HOME>/siteconfig/submit.site
# <TMP>/user/.ECCE/CONFIG.goldhost
#SBATCH --partition=debug
#SBATCH --nodes=1
#SBATCH --ntasks=1
#SBATCH --time=0:30:00
# The Launcher hands the memory limit to gensub in MB, and the M after the
# value is literal, so the unit is MB whatever the machine's .Q file says
# (memUnits there is not read). The suffix is spelled out rather than left
# to sbatch's default.
# Both of these lines are dropped entirely when the field is unset, so a
# blank memory or account box does not emit "--mem=" and fail the submit.
#SBATCH --mem=2000M
#SBATCH --account=proj1
#SBATCH --output=slurm.out
#SBATCH --error=slurm.err


#  Handle interrupts
canceljob() {
  echo $X_INTERRUPTED > /qtest/run/.ecce.status
  exit 1
}
trap canceljob INT TERM

#  Change to the run directory
cd /qtest/run || exit 1

#  Remove any left-over ecce files from previous runs
rm -f /qtest/run/.ecce.status core
rm -f /qtest/run/ecce.submit.log
touch /qtest/run/ecce.submit.log

#  Exit status and ECCE states...
X_INTERRUPTED=302       # caught interrupt - kill 
X_FILE_EXIST=211        # in/out file does not exist
X_UNEXPECTED_CORE=221   # code exit 0 but core exists
X_NOT_NORMAL=231        # code exit 0 but no normal-termination line
X_NOT_CONVERGED=241     # code exit 0 but it says it did not converge

#  Setting environment variables...

#  Keep Open MPI shared memory files with the job, not in /dev/shm
export OMPI_MCA_btl_sm_backing_directory=/qtest/run

printf "Starting Job: " >> /qtest/run/ecce.submit.log
date >> /qtest/run/ecce.submit.log
printf "Starting Job (UTC): " >> /qtest/run/ecce.submit.log
date -u +%Y-%m-%dT%H:%M:%SZ >> /qtest/run/ecce.submit.log

#  - code/queue manager section...
ecceqm=<ECCE_HOME>/bin/ecce-qm
if [ -n "${ECCE_ECCEQM+set}" ]; then
  ecceqm=$ECCE_ECCEQM
fi
echo "Using ecce-qm path: $ecceqm" >> /qtest/run/ecce.submit.log
OMP_NUM_THREADS=1
export OMP_NUM_THREADS
ECCE_BASIS_DIR="<ECCE_HOME>/data/admin/basissets"
export ECCE_BASIS_DIR

#  - counterpoise: split the monomer decks off the input
if grep -q '^# ecce-run ' ecceqm.qmin || [ -e ecceqm.qmin.cp-all ]; then
  [ -e ecceqm.qmin.cp-all ] || cp ecceqm.qmin ecceqm.qmin.cp-all
  awk -v main=ecceqm.qmin -v ext=qmin 'BEGIN{o=main} /^# ecce-run /{o="ecce-cp-" $3 "." ext; next} {print > o}' ecceqm.qmin.cp-all
fi
if grep -q '^# ecce-point ' guess.qmorbin 2>/dev/null; then
  awk '/^# ecce-point /{if (o) close(o); o=sprintf("guess-point-%06d.qmorbin", $3); next} {print > o}' guess.qmorbin
fi
"$ecceqm" --results results.h5 ecceqm.qmin > ecceqm.qmout 2>&1

cpstatus=$?
if ls ecce-cp-*.qmin >/dev/null 2>&1; then
  for cpin in ecce-cp-*.qmin; do
    cpname=${cpin#ecce-cp-}; cpname=${cpname%.qmin}
    "$ecceqm" $cpin > ecce-cp-$cpname.out 2>&1 || cpstatus=1
  done
  { echo 'begin counterpoise'
    grep '^# ecce-cp-points ' ecceqm.qmin | awk '{print "points " $3}'
    echo "complex $(grep '^energy_total' ecceqm.qmout | tail -1 | awk '{print $2}')"
    for cpout in ecce-cp-*.out; do
      cpname=${cpout#ecce-cp-}; cpname=${cpname%.out}
      echo "$cpname $(grep '^energy_total' $cpout | tail -1 | awk '{print $2}')"
    done
    echo 'end counterpoise'; } >> ecceqm.qmout
fi
(exit $cpstatus)


#  - determine state...
exitStatus=$?
echo "ecce-qm exit status = $exitStatus" >> /qtest/run/ecce.submit.log

#  look for suspicious core
if [ -e core ]; then
  echo "Unexpected core - setting status to X_UNEXPECTED_CORE" >> /qtest/run/ecce.submit.log
  exitStatus=$X_UNEXPECTED_CORE
fi

if [ ! -e /qtest/run/ecceqm.qmout ]; then
  echo "Output file ecceqm.qmout does not exist - setting status to failed" >> /qtest/run/ecce.submit.log
  exitStatus=$X_FILE_EXIST
fi

if [ "$exitStatus" = 0 ]; then
  if ! grep -q "end_of_output" /qtest/run/ecceqm.qmout; then
    echo "No 'end_of_output' in ecceqm.qmout - setting status to failed" >> /qtest/run/ecce.submit.log
    exitStatus=$X_NOT_NORMAL
  fi
fi
echo "Final exit status = $exitStatus" >> /qtest/run/ecce.submit.log

printf "Completed Job: " >> /qtest/run/ecce.submit.log
date >> /qtest/run/ecce.submit.log
printf "Completed Job (UTC): " >> /qtest/run/ecce.submit.log
date -u +%Y-%m-%dT%H:%M:%SZ >> /qtest/run/ecce.submit.log

if [ ! -e /qtest/run/.ecce.status ]; then
  echo $exitStatus > /qtest/run/.ecce.status
fi

#  Adding ecce log info to output file for debugging...
if [ ! -e ecceqm.qmout ]; then touch /qtest/run/ecceqm.qmout; fi
echo "" >> /qtest/run/ecceqm.qmout 
echo "-----ECCE Log Information-----" >> /qtest/run/ecceqm.qmout 
cat /qtest/run/ecce.submit.log >> /qtest/run/ecceqm.qmout 
rm -f /qtest/run/ecce.submit.log

exit 0
