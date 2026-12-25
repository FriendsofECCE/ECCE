#!/bin/bash
# The Python inside ECCE.app (#133): with no other Python on the PATH, the
# first-start window opens and a Theory Details dialog builds, without wxPython.  Everything
# runs in the app's own environment (ECCE_APP_RUN, see ecce.sh) whose
# PATH holds only the bundled Python and /usr/bin and friends, so a Python
# of the machine's own cannot be what answers.
# Usage: python-check.sh <ECCE.app> <out-dir>
APP=$(cd "$1" && pwd)
mkdir -p "$2"
OUT=$(cd "$2" && pwd)
RES=$APP/Contents/Resources
REPO=$(cd "$(dirname "$0")/../.." && pwd)
SUMMARY=$OUT/summary.txt
: > "$SUMMARY"
rc=0
say() { echo "$@" | tee -a "$SUMMARY"; }
fail() { say "FAIL: $*"; rc=1; }
inapp() { ECCE_APP_RUN=1 "$APP/Contents/MacOS/ecce" "$@"; }
limit() { local s=$1; shift; perl -e 'alarm shift; exec @ARGV' "$s" "$@"; }

export ECCE_REALUSERHOME=$OUT/home
rm -rf "$ECCE_REALUSERHOME"; mkdir -p "$ECCE_REALUSERHOME/.ECCE"

py=$(inapp /bin/sh -c 'command -v python3')
say "python3 in the app's environment: $py"
[ "$py" = "$RES/python/bin/python3" ] || fail "python3 is not the bundled one"
inapp python3 -c 'import wx' 2>/dev/null && fail "wxPython is in the app (#1157)"
inapp python3 -c 'import numpy' 2>/dev/null && fail "numpy is in the app (#1167)"

# The first-start window (--change: a plain start no longer asks, #767):
# shot saved, answered, left.  A private ECCE_HOME
# without the server package, whose presence makes the window skip.
FH=$OUT/ecce-home
rm -rf "$FH"; mkdir -p "$FH/bin" "$FH/siteconfig"
for f in "$RES"/ecce/bin/*; do
  case "$f" in */ecce-dataserver-start) ;; *) ln -s "$f" "$FH/bin/" ;; esac
done
ln -s "$RES/ecce/data" "$FH/data"
shot=$OUT/first-start.png
fs() { ECCE_FIRST_START_ANSWER=local ECCE_FIRST_START_SHOT=$shot \
  ECCE_APP_RUN=1 "$APP/Contents/MacOS/ecce" env ECCE_HOME="$FH" "$FH/bin/ecce-first-start" "$@"; }
say "first-start --check: $(fs --check 2>&1)"
ECCE_FIRST_START_ANSWER=local ECCE_FIRST_START_SHOT=$shot ECCE_APP_RUN=1 \
  limit 90 "$APP/Contents/MacOS/ecce" env ECCE_HOME="$FH" "$FH/bin/ecce-first-start" --change > "$OUT/first-start.log" 2>&1
r=$?
say "first-start window: exit $r, picture $( [ -s "$shot" ] && echo saved || echo MISSING )"
[ "$r" = 0 ] && [ -s "$shot" ] || { fail "first-start window"; tail -5 "$OUT/first-start.log" | tee -a "$SUMMARY"; }

# A Theory Details dialog, by its Python name: without wxPython it must become
# the .dlg one.  --inventory builds the same description without a window.
# MOPAC's files are in its code pack (#475), or in scripts/ in a build without packs.
script=$(find "$RES/ecce" -name mopactheory.py | head -1)
: > "$OUT/restore.in"
args=("$OUT/restore.in" 9 NO_GUIValues Writable DebugOff SCF RHF Energy harness 0 C1 10 1 1 5 2 3)
( cd "$RES/ecce/scripts/codereg" && PYTHONPATH=$PWD PYTHONDONTWRITEBYTECODE=1 ECCE_APP_RUN=1 \
    limit 120 "$APP/Contents/MacOS/ecce" python3 "$script" "${args[@]}" ) > "$OUT/theory.log" 2>&1
r=$?
inapp "$RES/ecce/bin/ecce-dialog" --inventory "${script%.py}.dlg" "${args[@]}" > "$OUT/inventory.json" 2>> "$OUT/theory.log"
n=$(python3 -c 'import json,sys; print(len(json.load(open(sys.argv[1]))["widgets"]))' "$OUT/inventory.json" 2>/dev/null)
say "Theory Details dialog (mopactheory): exit $r, widgets: ${n:-none}"
[ "${n:-0}" -gt 0 ] && [ "$r" = 0 ] || { fail "Theory Details dialog"; tail -15 "$OUT/theory.log" | tee -a "$SUMMARY"; }
rm -rf "$FH"   # symlinks into the app would be uploaded with the artifact
exit $rc
