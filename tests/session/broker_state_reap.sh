#!/bin/bash
# #1318: a dead session's broker state, the broker_<key> file and
# ecce-broker-win's broker_<key>.d folder alike, is removed by the reap
# sweep (live = a program holds the session's lease) and by
# ecce-broker-win's start sweep on Windows (live = the folder's mosquitto
# runs; a stand-in probe replaces tasklist here). A live session's, a young
# one's and another host's are kept.
# Usage: broker_state_reap.sh SOURCE_DIR
set -u
src="${1:?source dir}"
gw="$src/packaging/gateway"
work="$(mktemp -d)"
holder=""
release() { [ -z "$holder" ] || { kill "$holder" 2>/dev/null; wait "$holder" 2>/dev/null; holder=""; }; }
trap 'release; rm -rf "$work"' EXIT
mkdir -p "$work/home/.ECCE" "$work/ecce/bin"
S="$work/home/.ECCE"
export ECCE_REALUSERHOME="$work/home" ECCE_HOME="$work/ecce" \
       ECCE_SESSION_LIVENESS=lease HOST=testhost
unset ECCE_HOST ECCE_SESSION_ID ECCE_NO_MESSAGING ECCE_GATEWAY_LOCKED ECCE_NO_REAP
. "$gw/ecce-session-lib.sh"
fail=0
check() {  # name got want
  if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got [$2], want [$3]"; fail=1; fi
}
state() {  # file and folder of a key: kept/gone each
  local a=gone b=gone
  [ -e "$S/broker_$1" ] && a=kept
  [ -e "$S/broker_$1.d" ] && b=kept
  echo "$a$b"
}
plant() {  # key age [winpid]: what ecce-broker-win leaves when its stop never runs
  mkdir -p "$S/broker_$1.d/a1"
  printf 'host=127.0.0.1\nport=50000\n' > "$S/broker_$1"
  [ -z "${3:-}" ] || echo "$3" > "$S/broker_$1.d/mosquitto.winpid"
  echo log > "$S/broker_$1.d/a1/mosquitto.log"
  [ -z "$2" ] || find "$S/broker_$1" "$S/broker_$1.d" -exec touch -d "$2" {} +
}

dead=testhost_00000000000dead0
live=testhost_00000000000a1100
young=testhost_0000000000000ee0
other=otherhost_0000000000dead00
plant "$dead" '-10 minutes'
plant "$live" '-10 minutes'
plant "$young" ''
plant "$other" '-10 minutes'
rm -f "$S/broker_testhost_00000000000dead1"
mkdir -p "$S/broker_testhost_00000000000dead1.d"   # a folder whose file went
touch -d '-10 minutes' "$S/broker_testhost_00000000000dead1.d"

# The live session: one of its programs holds its lease (SessionLease.H).
mkdir -p "$S/leases/$live"
lease="$S/leases/$live/organizer.$$"
: > "$lease"
flock -F "$lease" sleep 120 >/dev/null 2>&1 & holder=$!   # -F: the holder is $holder
sleep 0.5

ECCE_GATEWAY_LOCKED=1 ECCE_REAP_QUIET=1 "$gw/ecce-gateway-reap" 2>"$work/err"
check "a dead session's broker file and folder go" "$(state "$dead")" gonegone
check "a folder whose file already went goes" "$(state testhost_00000000000dead1)" gonegone
check "a live session's file and folder are kept" "$(state "$live")" keptkept
check "a session younger than a minute is kept" "$(state "$young")" keptkept
check "another host's are kept" "$(state "$other")" keptkept
check "the sweep says nothing on stderr" "$(cat "$work/err")" ""
release
rm -rf "$S"/broker_* "$S/leases"

# --- ecce-broker-win's start sweep (Windows) ---------------------------
printf '#!/bin/sh\n[ "$1" = 1111 ]\n' > "$work/probe"; chmod +x "$work/probe"
own=testhost_0000000000000c0e
plant "$own" '-10 minutes' 2222        # the session being started
plant "$dead" '-10 minutes' 2222
plant "$live" '-10 minutes' 1111
plant "$young" '' 2222
plant "$other" '-10 minutes' 2222
fileonly=testhost_00000000000f11e0     # the Organizer's own broker (#990), or -remote
printf 'host=127.0.0.1\nport=50001\n' > "$S/broker_$fileonly"
touch -d '-10 minutes' "$S/broker_$fileonly"
mkdir -p "$S/broker_testhost_00000000000dead1.d"   # no pid at all, file gone
touch -d '-2 days' "$S/broker_testhost_00000000000dead1.d"
oldlive=testhost_00000000000a12ee      # an older version's folder: no winpid
plant "$oldlive" '-10 minutes'
ECCE_SESSION_ID=${own#testhost_} ECCE_BROKER_PID_PROBE="$work/probe" \
  bash "$src/packaging/windows/ecce-broker-win" sweep 2>"$work/err"
check "win: a dead broker's file and folder go" "$(state "$dead")" gonegone
check "win: no winpid, unchanged for two days: kept" "$(state testhost_00000000000dead1)" gonekept
check "win: no winpid, changed 10 minutes ago: kept" "$(state "$oldlive")" keptkept
check "win: the session being started is kept" "$(state "$own")" keptkept
check "win: a running broker's are kept" "$(state "$live")" keptkept
check "win: a broker younger than a minute is kept" "$(state "$young")" keptkept
check "win: another host's are kept" "$(state "$other")" keptkept
check "win: a broker file with no folder is kept" "$(state "$fileonly")" keptgone
check "win: the sweep says nothing on stderr" "$(cat "$work/err")" ""
exit $fail
