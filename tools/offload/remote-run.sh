#!/bin/bash
# Runs on the offload host (sent by run-offload.sh).  $1 = ref, $2... = command.
set -u
ref=$1; shift
cmd=$1; shift
# Set by run-offload.sh: OFF (work root), MODE (container|native), SLOTS, JOBS,
# KEEP (build trees kept; 0 = all), BUILDWRAP (a prefix for ninja, e.g. srun
# on a host whose CPUs are shared through Slurm).
OFF=${OFF:-$HOME/ecce-offload}
MODE=${MODE:-container}
REPO_URL=https://github.com/FriendsofECCE/ECCE.git
IMAGE=ecce-trixie-build
SLOTS=${SLOTS:-2}
JOBS=${JOBS:-6}
KEEP=${KEEP:-0}
mkdir -p "$OFF"/{src,wt,build,logs,locks,home,cache,tmp}

safe=$(printf %s "$ref" | tr -c 'A-Za-z0-9._-' '_')
stamp=$(date +%Y%m%d-%H%M%S)
log=$OFF/logs/$stamp-$safe-$$.log
exec 3>&1
# Everything below goes to the log; the summary is printed on fd 3.
exec >"$log" 2>&1
say() { echo "$@" >&3; }
fail() { say "FAIL: $*  (log: $(hostname):$log)"; exit 1; }

# Per-ref lock: two jobs on one ref would share one build directory.
exec 8>"$OFF/locks/ref-$safe"
if ! flock -n 8; then say "waiting: another job is using ref $ref"; flock 8; fi

# Slot lock: at most $SLOTS jobs at once.
got=
while [ -z "$got" ]; do
    for i in $(seq 1 $SLOTS); do
        exec 9>"$OFF/locks/slot$i"
        if flock -n 9; then got=$i; break; fi
    done
    [ -n "$got" ] || { [ -n "${told:-}" ] || say "waiting: all $SLOTS slots busy"; told=1; sleep 15; }
done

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
      *) git fetch --depth 50 origin "$name" || true ;;
    esac
) 7>"$OFF/locks/git" || fail "git fetch"
cd "$OFF/src"
# The just-fetched origin/<ref> first: a stale local branch of the same
# name (a host with an old local main) must not win.
sha=$(git rev-parse --verify -q "origin/$ref^{commit}" || git rev-parse --verify -q "$ref^{commit}") \
    || fail "ref $ref not found on GitHub (push it first)"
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
[ "${avail:-0}" -ge 30 ] || fail "only ${avail}G free under $OFF (need 30G)"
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
  ctesti)   inner='install_tree && cd $BLD/bi && ECCE_TEST_HOME=$BLD/install ECCE_TEST_WRAPPERS=$BLD/install-bin ctest -j${CTEST_JOBS:-2} --no-tests=error --output-on-failure "$@"' ;;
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
if [ "$MODE" = container ]; then
    podman run --rm --memory 12g --memory-swap 12g --userns=keep-id --shm-size 1g \
        -e HOME=/work/home -e USER="$(id -un)" -e LOGNAME="$(id -un)" -e SRC=/work/src -e BLD=/work/build -e TERM=dumb \
        -e CTEST_OUTPUT_ON_FAILURE=1 \
        -v "$wt":/work/src -v "$bdir":/work/build -v "$OFF/home/$safe":/work/home \
        -w /work/src "$IMAGE" bash -c "$prelude
$inner" bash "$@" </dev/null
else
    PATH=$PATH:/usr/sbin:/sbin HOME=$OFF/home/$safe SRC=$wt BLD=$bdir XDG_CACHE_HOME=$OFF/cache TMPDIR=$OFF/tmp \
        TERM=dumb CTEST_OUTPUT_ON_FAILURE=1 \
        bash -c "$prelude
$inner" bash "$@" </dev/null
fi
rc=$?
secs=$(( $(date +%s) - start ))
echo "temperatures at end: $(temps)"

say "---- last lines of the log ----"
tail -n 25 "$log" >&3
if [ $rc -eq 0 ]; then verdict=PASS; elif [ $rc -eq 77 ]; then verdict=SKIP; else verdict=FAIL; fi
say "$verdict: $cmd $* on $ref (${sha:0:10}) exit $rc, ${secs}s  (log: $(hostname):$log)"
exit $rc
