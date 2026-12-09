#!/bin/bash
# Run a long ECCE build or test suite on an offload machine.
#   run-offload.sh [--host nerdegg|niobium|beryllium|radium|raman|auto] <git ref> <build|ctest [-R re]|teaching|apps|apptest <test.py ...>|clip|run ... (builds+installs first)|runraw ...> [args]
# The ref must already be pushed to GitHub.  See tools/offload/README.md.
set -eu
host=auto
if [ "${1:-}" = --host ]; then host=$2; shift 2; fi
if [ $# -lt 2 ]; then
    sed -n '2,4p' "$0" | sed 's/^# \{0,1\}//' >&2
    exit 2
fi
here=$(cd "$(dirname "$0")" && pwd)

# Per-host settings: work root, container or native, parallel jobs, ninja -j.
conf() {
    case $1 in
      # Both hosts have 6 physical cores (nproc counts 12 threads) and are
      # shared: one job at a time, 4 build jobs, so 2 cores stay free.  Pre-merge
      # suites: ctesti -LE long (the release run keeps the long tests).
      # NerdEgg: 6 physical cores (nproc counts 12), shared: one job at a
      # time, 4 build jobs, so 2 cores stay free.  Pre-merge suites:
      # ctesti -LE long (the release run keeps the long tests).
      # Builds run outside Slurm for now; to go back through it,
      # BUILDWRAP="srun -c 4 --mem=12G --".
      # DISPLAY=:987 has no server: over ssh DISPLAY is unset and the
      # wrappers fall back to :0, the user's screen.
      # One job per host: a build or install is disk-heavy, and two at once
      # slow everything; JOBS never above the physical core count.
      # MEMCAP: the job runs in a user systemd scope with that memory limit
      # (swap held to 2G). Codex builds on nerdegg too; unbounded jobs beside
      # them pushed it into swap until it stopped answering (2026-12-04).
      nerdegg)   echo 'OFF=$HOME/ecce-offload MODE=native SLOTS=1 JOBS=4 CTEST_JOBS=3 KEEP=3 BUILDWRAP= DISPLAY=:987 MEMCAP=12G' ;;
      # The user's two desktops (niobium 8 threads, beryllium 20 cores;
      # two jobs at 10, not more: oversubscribed jobs all finish later):
      # whichever the user is not sitting at is an offload host.
      # beryllium is reached through its reverse tunnel (ssh alias).
      niobium)   echo 'OFF=$HOME/tmp/ecce/offload MODE=native SLOTS=1 JOBS=4 CTEST_JOBS=2 KEEP=3 BUILDWRAP=nice\ -n\ 10 DISPLAY=:987' ;;
      # radium (6 physical cores) only when the user lends it, by name;
      # auto never picks it.
      radium)    echo 'OFF=$HOME/ecce-offload MODE=native SLOTS=1 JOBS=5 CTEST_JOBS=2 KEEP=4 BUILDWRAP=nice\ -n\ 10 DISPLAY=:987' ;;
      # raman (the instrument computer at work, 4 cores) only by name, as
      # radium is: auto's order below leaves both out.  3 build jobs, so a
      # measurement running on it still has a core.
      raman)     echo 'OFF=$HOME/ecce-offload MODE=native SLOTS=1 JOBS=3 CTEST_JOBS=2 KEEP=3 BUILDWRAP=nice\ -n\ 10 DISPLAY=:987 PATH=$HOME/.local/bin:/usr/local/bin:/usr/bin:/bin' ;;
      beryllium) echo 'OFF=$HOME/ecce-offload MODE=native SLOTS=1 JOBS=16 CTEST_JOBS=4 KEEP=12 BUILDWRAP=nice\ -n\ 10 DISPLAY=:987 PATH=/opt/orca/orca_6_1_1_linux_x86-64_shared_openmpi418_nodmrg:$HOME/opt/xtb-git/bin:$HOME/opt/crest-git/bin:/usr/local/bin:/usr/bin:/bin' ;;
      # Tests only (tests/tools/offload_orphans_test.py), with ECCE_OFFLOAD_SSH set.
      localtest) echo "OFF=$ECCE_OFFLOAD_TEST_OFF MODE=native SLOTS=1 JOBS=1 KEEP=0 BUILDWRAP=" ;;
      *) echo "unknown host $1" >&2; return 1 ;;
    esac
}
# Free slots on a host (-1 if unreachable, within 5 s).
on() {  # run a command line on a host; niobium is this machine
    if [ "$1" = niobium ]; then shift; bash -c "$*"; else
        local h=$1; shift; ssh -o BatchMode=yes -o ConnectTimeout=5 -o ServerAliveInterval=30 "$h" "$*"; fi
}
free() {
    on "$1" "$(conf "$1"); n=0; mkdir -p \$OFF/locks;
      for i in \$(seq 1 \$SLOTS); do ( exec 9>\$OFF/locks/slot\$i; flock -n 9 ) && n=\$((n+1)); done; echo \$n" 2>/dev/null || echo -1
}
# The desktop the user is at (niobium or beryllium) is not used by auto;
# set it with: echo beryllium > ~/.config/ecce-offload/desktop
desktop=$(cat "$HOME/.config/ecce-offload/desktop" 2>/dev/null || echo niobium)
host_free() { [ "$1" != "$desktop" ]; }
if [ "$host" != auto ] && ! host_free "$host"; then
    echo "offload: $host is the desktop in use (~/.config/ecce-offload/desktop); use --host only if the user agreed" >&2
    exit 3
fi
if [ "$host" = auto ]; then
    # NerdEgg first, then the user's desktop machine he is not at.
    # A host that does not answer is skipped; a full one queues the job.
    order="nerdegg beryllium niobium"
    host= queue=
    for h in $order; do
        if ! host_free "$h"; then
            echo "offload: $h is the desktop in use, skipped" >&2; continue
        fi
        n=$(free "$h")
        [ "$n" -ge 0 ] || { echo "offload: $h unreachable, skipped" >&2; continue; }
        [ -n "$queue" ] || queue=$h
        if [ "$n" -gt 0 ]; then host=$h; break; fi
    done
    host=${host:-$queue}
    if [ -z "$host" ]; then
        echo "offload: no host reachable; run the command locally (niobium)" >&2
        exit 3
    fi
    echo "offload host: $host" >&2
fi
# JOBID names this job on the host, so a cancel kills its process group only.
JOBID=$(date +%s)-$$-$RANDOM
envs="$(conf "$host") JOBID=$JOBID OFFLOAD_CLIENT=$(hostname):$$"
args=$(printf '%q ' "$@")
cap=$(printf '%s\n' $envs | sed -n 's/^MEMCAP=//p')
wrap=
[ -z "$cap" ] || wrap="systemd-run --user --scope -q -p MemoryMax=$cap -p MemorySwapMax=2G"
# remote-run.sh is sent on stdin, so the host needs no checkout to start from.
SSH=${ECCE_OFFLOAD_SSH:-ssh}
remote() {  # remote <script args>: run remote-run.sh on the host
    # --cancel and --follow are bookkeeping, not the job: no memory scope.
    local w=$wrap
    case ${1:-} in --cancel|--follow) w= ;; esac
    if [ "$host" = niobium ]; then nice -n 19 bash -c "env $envs $w bash -s -- $*" < "$here/remote-run.sh"
    else $SSH -o BatchMode=yes -o ConnectTimeout=5 -o ServerAliveInterval=30 "$host" "env $envs $w bash -s -- $*" < "$here/remote-run.sh"; fi
}
# A killed wrapper (TaskStop, Ctrl-C, closed terminal) must not leave the job
# holding the host's slot: ask the host to kill this job's process group.
cancel() {
    trap '' INT TERM HUP
    echo "offload: cancelling job $JOBID on $host" >&2
    timeout 60 bash -c "$(declare -f remote); here=$here host=$host envs='$envs' wrap='$wrap' SSH='$SSH'; remote --cancel $JOBID" >&2 || true
    kill "$pid" 2>/dev/null
    exit 130
}
trap cancel INT TERM HUP
remote "$args" &
pid=$!
rc=0
while :; do wait "$pid" && break; rc=$?; kill -0 "$pid" 2>/dev/null || break; done
# ssh exits 255 when the connection itself failed, not the command.  The job
# is still running on the host, so reconnect and follow its log: a blink after
# six hours of tests used to lose the whole run (2026-12-09).  --follow also
# tells the host's watcher that a client is still there.
tries=0
while [ "$rc" = 255 ] && [ "$host" != niobium ] && [ $tries -lt "${RECONNECT_TRIES:-120}" ]; do
    tries=$((tries + 1))
    echo "offload: connection to $host lost; following job $JOBID (try $tries)" >&2
    remote --follow "$JOBID" &
    pid=$!
    rc=0; wait "$pid" || rc=$?
    case $rc in
      255|3) sleep "${RECONNECT_WAIT:-15}"; rc=255 ;;   # dropped again: try once more
      2) echo "offload: job $JOBID is no longer on $host" >&2; rc=255; break ;;
      *) break ;;
    esac
done
exit $rc
