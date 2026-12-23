#!/bin/bash
# The Python inside ECCE.app (#133): with no other Python on the PATH, the
# first-start window opens and a Theory Details dialog builds.  Everything
# runs in the app's own environment (ECCE_APP_RUN, see ecce.sh) whose
# PATH holds only the bundled Python and /usr/bin and friends, so a Python
# or wxPython of the machine's own cannot be what answers.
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
inapp python3 -c 'import sys, wx; print(sys.version.split()[0], "wxPython", wx.version(), sys.prefix)' \
  2>&1 | tee -a "$SUMMARY" | grep -q wxPython || fail "import wx"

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

# A Theory Details dialog through the dialog suite's own introspection shim,
# which runs the real script with its real argument list.
# MOPAC's files are in its code pack (#475), or in scripts/ in a build without packs.
ECCE_HARNESS_SCRIPT=$(find "$RES/ecce" -name mopactheory.py | head -1)
export ECCE_HARNESS_SCRIPT
export ECCE_HARNESS_OUT=$OUT/inventory.json
export PYTHONPATH=$RES/ecce/scripts/codereg PYTHONDONTWRITEBYTECODE=1
: > "$OUT/restore.in"
# The dialog reports to a UDP port; the real listener keeps it from failing.
inapp python3 -c '
import socket, sys, time
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.bind(("127.0.0.1", 0))
open(sys.argv[1], "w").write(str(s.getsockname()[1])); time.sleep(150)' "$OUT/port" &
lis=$!
for _ in 1 2 3 4 5 6 7 8 9 10; do [ -s "$OUT/port" ] && break; sleep 1; done
( cd "$RES/ecce/scripts/codereg" && limit 120 env ECCE_APP_RUN=1 "$APP/Contents/MacOS/ecce" \
    python3 "$REPO/tests/dialogs/_introspect.py" "$OUT/restore.in" "$(cat "$OUT/port")" NO_GUIValues Writable DebugOff \
    SCF RHF Energy harness 0 C1 10 1 1 5 2 3 ) > "$OUT/theory.log" 2>&1
r=$?
kill $lis 2>/dev/null
n=$(python3 -c 'import json,sys; print(len(json.load(open(sys.argv[1]))["widgets"]))' "$OUT/inventory.json" 2>/dev/null)
say "Theory Details dialog (mopactheory.py): exit $r, widgets: ${n:-none}"
[ "${n:-0}" -gt 0 ] && [ "$r" = 0 ] || { fail "Theory Details dialog"; tail -15 "$OUT/theory.log" | tee -a "$SUMMARY"; }
rm -rf "$FH"   # symlinks into the app would be uploaded with the artifact
exit $rc
