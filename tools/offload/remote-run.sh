#!/bin/bash
# Runs on the offload host (sent by run-offload.sh).  $1 = ref, $2... = command.
set -u
# JOBID: set by run-offload.sh, so a cancel can find this job's process group
# (never by tool name: that would kill other people's runs).
JOBID=${JOBID:-local-$$}
OFF=${OFF:-$HOME/ecce-offload}
GRACE=${CANCEL_GRACE:-10}

# Kill one job: its process group (recorded by the launcher below) and its
# driver, TERM first and KILL after $GRACE seconds.
cancel_job() {
    local id=$1 pids= f pg dp i
    dp=$(cat "$OFF/locks/job-$id" 2>/dev/null)
    for f in $(grep -l "^job=$id\$" "$OFF"/locks/slot*.holder 2>/dev/null); do
        pg=$(cat "${f%.holder}.pgid" 2>/dev/null)
        [ -z "$pg" ] || pids="$pids -$pg"
    done
    [ -z "$dp" ] || pids="$pids $dp"
    [ -n "$pids" ] || { echo "cancel: no job $id on $(hostname)"; return 0; }
    kill -TERM -- $pids 2>/dev/null
    for i in $(seq 1 "$GRACE"); do
        kill -0 -- $pids 2>/dev/null || { echo "cancel: job $id stopped"; return 0; }
        sleep 1
    done
    kill -KILL -- $pids 2>/dev/null
    echo "cancel: job $id killed"
}
# Follow a running job from a new connection: the client lost its ssh and came
# back, so stream the log it has not seen and end with the job's exit status.
# Touching alive-$id is what tells the job's watcher a client is still there.
follow_job() {
    local id=$1 lf rcf from tot p0=$PPID
    lf=$(cat "$OFF/locks/log-$id" 2>/dev/null) || true
    rcf=$OFF/locks/rc-$id
    [ -n "${lf:-}" ] && [ -e "$lf" ] || { echo "follow: no job $id on $(hostname)"; return 2; }
    from=$(( $(wc -l <"$lf") + 1 ))
    while :; do
        touch "$OFF/locks/alive-$id"
        tot=$(wc -l <"$lf")
        if [ "$tot" -ge "$from" ]; then
            sed -n "$from,${tot}p" "$lf"
            from=$((tot + 1))
        fi
        [ -e "$rcf" ] && break
        # Reparented: this client's ssh is gone too.  Stop touching the alive
        # file, so the watcher's window starts running again.
        [ "$(ps -o ppid= -p $$ 2>/dev/null | tr -d ' ')" = "$p0" ] || return 3
        sleep "${FOLLOW_POLL:-10}"
    done
    return "$(cat "$rcf")"
}
if [ "${1:-}" = --cancel ]; then cancel_job "$2"; exit 0; fi
if [ "${1:-}" = --follow ]; then follow_job "$2"; exit $?; fi

ref=$1; shift
cmd=$1; shift
# Set by run-offload.sh: OFF (work root), MODE (container|native), SLOTS, JOBS,
# KEEP (build trees kept; 0 = all), BUILDWRAP (a prefix for ninja, e.g. srun
# on a host whose CPUs are shared through Slurm).
MODE=${MODE:-container}
REPO_URL=${REPO_URL:-https://github.com/FriendsofECCE/ECCE.git}
IMAGE=ecce-trixie-build
SLOTS=${SLOTS:-2}
JOBS=${JOBS:-6}
KEEP=${KEEP:-0}
mkdir -p "$OFF"/{src,wt,build,logs,locks,home,cache,tmp}
echo $$ > "$OFF/locks/job-$JOBID"
# The holder files go with a normal end, so a stale pgid is never signalled.
# rc-$JOBID is what a reconnecting client waits for: write it however the job
# ends, or a follower would wait for a job that is already gone.
on_exit() {
    local rc=$?
    echo "$rc" >"$OFF/locks/rc-$JOBID"
    rm -f "$OFF/locks/job-$JOBID" "$OFF/locks/alive-$JOBID"
    [ "$(sed -n s/^pid=//p "$OFF/locks/slot${got:-0}.holder" 2>/dev/null)" = $$ ] &&
        rm -f "$OFF/locks/slot$got".{holder,pgid}
    # Keep only the last few jobs' breadcrumbs.
    ls -1t "$OFF"/locks/rc-* 2>/dev/null | tail -n +20 | while read -r f; do
        rm -f "$f" "${f/\/rc-//log-}"
    done
    return 0
}
trap on_exit EXIT

safe=$(printf %s "$ref" | tr -c 'A-Za-z0-9._-' '_')
stamp=$(date +%Y%m%d-%H%M%S)
log=$OFF/logs/$stamp-$safe-$$.log
exec 3>&1
# Everything below goes to the log; the summary is printed on fd 3.
exec >"$log" 2>&1
say() { echo "$@" >&3; }
fail() { say "FAIL: $*  (log: $(hostname):$log)"; exit 1; }

echo "$log" >"$OFF/locks/log-$JOBID"
# A lost ssh connection reparents this driver.  Its children would keep the
# slot for ever, but cancelling at once threw away hours of work whenever the
# link blinked, so wait: a client that reconnects with --follow touches
# alive-$JOBID, and the job is only cancelled once nobody has for
# $RECONNECT_WINDOW seconds.  WATCH_INTERVAL=0 turns the watcher off.
if [ "${WATCH_INTERVAL:-5}" -gt 0 ]; then
    ( ppid0=$PPID; drv=$$; lost=0
      while kill -0 $drv 2>/dev/null; do
          sleep "${WATCH_INTERVAL:-5}"
          if [ "$(ps -o ppid= -p $drv 2>/dev/null | tr -d ' ')" = "$ppid0" ]; then lost=0; continue; fi
          now=$(date +%s)
          [ "$lost" -gt 0 ] || lost=$now
          seen=$(stat -c %Y "$OFF/locks/alive-$JOBID" 2>/dev/null || echo 0)
          [ "$seen" -gt "$lost" ] || seen=$lost
          [ $((now - seen)) -ge "${RECONNECT_WINDOW:-900}" ] || continue
          echo "connection lost and no client for ${RECONNECT_WINDOW:-900}s: cancelling job $JOBID"
          cancel_job "$JOBID"; break
      done ) >>"$log" 2>&1 8>&- 9>&- 3>&- &
fi

# A driver killed without cleanup leaves its job running, and that job holds
# the ref and slot locks.  If the recorded holder pid is dead and its process
# group is still the job's (the leader is the job's bash), kill the group.
reclaim_stale() {
    local f hp hg n=1
    for f in "$OFF"/locks/slot*.holder; do
        [ -e "$f" ] || continue
        hp=$(sed -n 's/^pid=//p' "$f"); hg=$(cat "${f%.holder}.pgid" 2>/dev/null)
        [ -n "$hp" ] && [ -n "$hg" ] && ! kill -0 "$hp" 2>/dev/null || continue
        tr '\0' ' ' <"/proc/$hg/cmdline" 2>/dev/null | grep -q 'configure()' || continue
        say "reclaiming $(basename "${f%.holder}") from dead holder pid $hp ($(tr '\n' ' ' <"$f"))"
        echo "reclaiming $(basename "${f%.holder}") from dead holder pid $hp"
        kill -KILL -- "-$hg" 2>/dev/null; : >"${f%.holder}.pgid"; n=0
    done
    [ $n -eq 1 ] || sleep 1
    return 0
}
reclaim_stale

# Per-ref lock: two jobs on one ref would share one build directory.
exec 8>"$OFF/locks/ref-$safe"
if ! flock -n 8; then say "waiting: another job is using ref $ref"; flock 8; fi

# Slot lock: at most $SLOTS jobs at once.
got=
while [ -z "$got" ]; do
    for i in $(seq 1 $SLOTS); do
        exec 9>"$OFF/locks/slot$i"
        if flock -n 9; then got=$i; break; fi
        if reclaim_stale && flock -n 9; then got=$i; break; fi
    done
    if [ -z "$got" ]; then
        if [ -z "${told:-}" ]; then
            say "waiting: all $SLOTS slots busy"
            for i in $(seq 1 $SLOTS); do
                say "  slot $i held by: $(tr '\n' ' ' <"$OFF/locks/slot$i.holder" 2>/dev/null)"
            done
        fi
        told=1; sleep ${SLOT_POLL:-15}
    fi
done
printf 'pid=%s\njob=%s\nref=%s\ncmd=%s\nstart=%s\nclient=%s\n' \
    $$ "$JOBID" "$ref" "$cmd $*" "$(date '+%F %T')" "${OFFLOAD_CLIENT:-${SSH_CLIENT:-local}}" \
    >"$OFF/locks/slot$got.holder"
pgfile=$OFF/locks/slot$got.pgid
: >"$pgfile"

# Source: one clone, one detached worktree per ref.
(
    flock 7
    [ -d "$OFF/src/.git" ] || git clone --depth 50 "$REPO_URL" "$OFF/src" || exit 1
    cd "$OFF/src" || exit 1
    # Shallow, and only the branches asked for, to keep downloads small.
    name=${ref#origin/}
    git fetch --depth 50 origin "+refs/heads/main:refs/remotes/origin/main" || exit 1
    case $name in
      main|HEAD) ;;
      *[!0-9a-f]*|?|??|???) git fetch --depth 50 origin "+refs/heads/$name:refs/remotes/origin/$name" || git fetch --depth 50 origin "$name" ;;
      # GitHub serves a full SHA by id but not an abbreviated one: then fetch
      # every branch tip and look for it in their recent history.
      *) git fetch --depth 50 origin "$name" 2>/dev/null ||
           git fetch -q --depth 50 origin '+refs/heads/*:refs/remotes/origin/*' || true ;;
    esac
) 7>"$OFF/locks/git" || fail "git fetch"
cd "$OFF/src"
# The just-fetched origin/<ref> first: a stale local branch of the same
# name (a host with an old local main) must not win.
sha=$(git rev-parse --verify -q "origin/$ref^{commit}" || git rev-parse --verify -q "$ref^{commit}") \
    || fail "ref $ref not found on GitHub: not a branch, and no branch has it in its last 50 commits (pushed? give the full SHA or the branch name)"
# Every ref keeps a build tree of 8-16 GB; without a limit they filled
# a large disk.  Drop the oldest beyond $KEEP, then insist on room.
if [ "$KEEP" -gt 0 ]; then
    (
        flock 7
        ls -1t "$OFF/build" | grep -vx "$safe" | tail -n +"$KEEP" | while read -r old; do
            # A tree whose ref another running job holds is in use: keep it.
            ( flock -n 8 ) 8>"$OFF/locks/ref-$old" || { echo "keeping $old (in use)"; continue; }
            echo "pruning old build tree $old"
            rm -rf -- "${OFF:?}/build/$old" "${OFF:?}/home/$old"
            git -C "$OFF/src" worktree remove --force "$OFF/wt/$old" 2>/dev/null || rm -rf -- "${OFF:?}/wt/$old"
        done
        git -C "$OFF/src" worktree prune
    ) 7>"$OFF/locks/git"
fi
avail=$(df -P -BG "$OFF" | awk 'NR==2 {sub("G","",$4); print $4}')
[ "${avail:-0}" -ge "${MINFREE_G:-30}" ] || fail "only ${avail}G free under $OFF (need ${MINFREE_G:-30}G)"
temps() { command -v sensors >/dev/null && sensors 2>/dev/null | grep -E '^(Package|Core 0|CPU)' | tr -s ' ' | paste -sd ';' -; }
echo "temperatures at start: $(temps)"
wt=$OFF/wt/$safe
(
    flock 7
    if [ -d "$wt" ]; then git -C "$wt" checkout -q --detach -f "$sha"
    else git worktree add -q --detach "$wt" "$sha"; fi
) 7>"$OFF/locks/git" || fail "checkout"
bdir=$OFF/build/$safe
mkdir -p "$bdir" "$OFF/home/$safe"
echo "ref $ref = $sha, command: $cmd $*"
say "$(hostname): $ref = ${sha:0:10}, $cmd $* (slot $got)"

# $SRC is the checkout, $BLD the persistent per-ref build directory.
case $cmd in
  build)    inner='configure; ${BUILDWRAP:-} ninja -C $BLD/b -j'$JOBS' -k 0' ;;
  # --no-tests=error: a -R that matches nothing must fail, not pass green.
  ctest)    inner='configure; ${BUILDWRAP:-} ninja -C $BLD/b -j'$JOBS' -k 0 && cd $BLD/b && ctest -j${CTEST_JOBS:-2} --no-tests=error --output-on-failure "$@"' ;;
  # GUI tests (apps_*) use /opt/ecce without an install (the examples tests
  # skip when its Version differs); ctesti gives them this ref's.
  ctesti)   inner='install_tree && cd $BLD/bi && export ECCE_TEST_HOME=$BLD/install ECCE_TEST_WRAPPERS=$BLD/install-bin && smoke_first && ctest -j${CTEST_JOBS:-2} --no-tests=error --output-on-failure "$@"' ;;
  teaching) inner='configure; ${BUILDWRAP:-} ninja -C $BLD/b -j'$JOBS' -k 0 && cd $SRC && tests/teaching/run_tests.py --build $BLD/b --jobs 4 "$@"' ;;
  apps)     inner='install_tree; cd $SRC && ECCE_TEST_HOME=$BLD/install ECCE_TEST_WRAPPERS=$BLD/install-bin tests/apps/run_tests.py "$@"' ;;
  clip)     inner='install_tree; cd $SRC && ECCE_TEST_HOME=$BLD/install ECCE_TEST_WRAPPERS=$BLD/install-bin tests/apps/clip_test.py "$@"' ;;
  apptest)  inner='install_tree; cd $SRC && export ECCE_TEST_HOME=$BLD/install ECCE_TEST_WRAPPERS=$BLD/install-bin ECCE_TEST_BUILD=$BLD/bi && apptests "$@"' ;;
  # run builds and installs first, so a GUI test never runs an old install;
  # runraw skips that for commands that need no ECCE binaries.
  # A `bash -c` command gets pipefail in that shell only (bash -o pipefail),
  # not exported via SHELLOPTS: ECCE and the scripts it runs must see the shell
  # options a user's shell has, while a failing step before a pipe still fails the job.
  run)      inner='install_tree
cd $SRC
export ECCE_TEST_HOME=$BLD/install ECCE_TEST_WRAPPERS=$BLD/install-bin
set -o pipefail
withpipefail "$@"' ;;
  runraw)   inner='configure
cd $SRC
set -o pipefail
withpipefail "$@"' ;;
  *) fail "unknown command '$cmd' (build|ctest|ctesti|teaching|apps|apptest|clip|run|runraw)" ;;
esac
prelude='
# ccache (paths made relative, so every ref'"'"'s tree shares one cache) and mold
# when the host has them: a new branch then rebuilds only what it changed.
FAST=
if command -v ccache >/dev/null; then
  export CCACHE_BASEDIR=$OFF CCACHE_NOHASHDIR=1
  FAST="-DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache"
fi
command -v mold >/dev/null && FAST="$FAST -DCMAKE_LINKER_TYPE=MOLD"
configure() {
  [ -f $BLD/b/build.ninja ] || cmake -G Ninja -S $SRC -B $BLD/b -DECCE_REQUIRE_LIBSSH=ON $FAST || return 1
}
install_tree() {
  [ -f $BLD/bi/build.ninja ] || cmake -G Ninja -S $SRC -B $BLD/bi \
    -DCMAKE_INSTALL_PREFIX=$BLD/install -DECCE_HOME_DIR=$BLD/install \
    -DECCE_WRAPPER_DESTINATION=$BLD/install-bin -DECCE_REQUIRE_LIBSSH=ON $FAST || return 1
  ${BUILDWRAP:-} ninja -C $BLD/bi -j'$JOBS' -k 0 && ninja -C $BLD/bi install
}
# Do the windows open at all?  Known in a minute, before hours of GUI tests;
# those run whatever it says.  A ref without the test gives no result.  With
# the result in ECCE_SMOKE_LOG a full ctest repeats it and starts nothing.
smoke_first() {
  ctest -R "^smoke_windows\$" -V >$BLD/smoke.log 2>&1 || true
  grep -E "^[0-9]+: (windows do not open: |every window opens|SKIP: )" $BLD/smoke.log |
    head -n 1 | sed "s/^[0-9]*: //" >$BLD/smoke.new || true
  if [ -s $BLD/smoke.new ]; then
    cat $BLD/smoke.log; export ECCE_SMOKE_LOG=$BLD/smoke.log
    mv $BLD/smoke.new $BLD/smoke.txt
  fi
}
# run/runraw: a `bash -c CMD` gets pipefail in that shell only.
withpipefail() {
  if [ "${1:-}" = bash ] && [ "${2:-}" = -c ]; then shift; bash -o pipefail "$@"
  else "$@"; fi
}
# Each *.py argument is a test script; the arguments after it are its own.
# The job fails when any script fails (77 is a skip).
apptests() {
  local t= x r failed=0 ran=0
  local -a a=()
  for x in "$@" ""; do
    if [ -z "$x" ] || [[ $x == *.py ]]; then
      if [ -n "$t" ]; then
        echo "== $t ${a[*]}"; ran=$((ran+1))
        r=0; python3 "$t" "${a[@]}" || r=$?
        #  A skip here is nearly always a wrong --build (default build-cmake
        #  does not exist in the offload tree), so it fails the job.
        if [ $r -eq 77 ]; then echo "SKIPPED $t: counts as a failure (pass --build \$BLD/bi?)"; failed=1
        elif [ $r -ne 0 ]; then echo "FAILED $t rc=$r"; failed=1; fi
      fi
      t=$x; a=()
    else
      a+=("$x")
    fi
  done
  [ "$ran" -gt 0 ] || { echo "FAILED: no *.py test script named, nothing ran"; failed=1; }
  return $failed
}
set -e'

start=$(date +%s)
# Inside the container the checkout, build dir and home are /work/*; native
# hosts use the real paths.  Only the work root is ever written to.
# The work runs in its own session; the launcher records the group id, so a
# cancel kills exactly this job's processes.
launch() { setsid -w bash -c 'echo $$ >"$1"; shift; exec "$@" 3>&-' launcher "$pgfile" "$@"; }
rm -f "$bdir/smoke.txt"
smokewatch=
if [ "$cmd" = ctesti ]; then
    ( while [ ! -s "$bdir/smoke.txt" ]; do sleep 2; done
      say "smoke_windows: $(cat "$bdir/smoke.txt")" ) 8>&- 9>&- &
    smokewatch=$!
fi
if [ "$MODE" = container ]; then
    launch podman run --rm --memory 12g --memory-swap 12g --userns=keep-id --shm-size 1g \
        -e HOME=/work/home -e USER="$(id -un)" -e LOGNAME="$(id -un)" -e SRC=/work/src -e BLD=/work/build -e TERM=dumb \
        -e CTEST_OUTPUT_ON_FAILURE=1 \
        -v "$wt":/work/src -v "$bdir":/work/build -v "$OFF/home/$safe":/work/home \
        -w /work/src "$IMAGE" bash -c "$prelude
$inner" bash "$@" </dev/null
else
    launch env PATH=$PATH:/usr/sbin:/sbin HOME=$OFF/home/$safe SRC=$wt BLD=$bdir XDG_CACHE_HOME=$OFF/cache TMPDIR=$OFF/tmp \
        TERM=dumb CTEST_OUTPUT_ON_FAILURE=1 \
        bash -c "$prelude
$inner" bash "$@" </dev/null
fi
rc=$?
secs=$(( $(date +%s) - start ))
[ -z "$smokewatch" ] || kill "$smokewatch" 2>/dev/null || true
echo "temperatures at end: $(temps)"

say "---- last lines of the log ----"
tail -n 25 "$log" >&3
#  `ctest ...; echo rc=$?` ends with 0 whatever ctest found.
if [ $rc -eq 0 ] && grep -q '^Errors while running CTest' "$log"; then rc=8; fi
if [ $rc -eq 0 ]; then verdict=PASS; elif [ $rc -eq 77 ]; then verdict=SKIP; else verdict=FAIL; fi
summary="$verdict: $cmd $* on $ref (${sha:0:10}) exit $rc, ${secs}s  (log: $(hostname):$log)"
if grep -qs "windows do not open" "$bdir/smoke.txt"; then
    summary="$(cat "$bdir/smoke.txt")
$summary"
fi
say "$summary"
echo "$summary"          # in the log as well: a reconnected client reads it there
exit $rc
