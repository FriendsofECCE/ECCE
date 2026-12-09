#!/bin/bash
# #1318: the reap sweep removes a dead session's broker state, the
# broker_<key> file and ecce-broker-win's broker_<key>.d folder alike, and
# keeps a live session's, a young one's and another host's.
# Usage: broker_state_reap.sh SOURCE_DIR
set -u
src="${1:?source dir}"
gw="$src/packaging/gateway"
work="$(mktemp -d)"
holder=""
trap '[ -n "$holder" ] && kill $holder 2>/dev/null; rm -rf "$work"' EXIT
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
plant() {  # key age: what ecce-broker-win leaves when its stop never runs
  mkdir -p "$S/broker_$1.d/a1"
  printf 'host=127.0.0.1\nport=50000\n' > "$S/broker_$1"
  echo 4242 > "$S/broker_$1.d/mosquitto.pid"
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
flock "$lease" sleep 120 & holder=$!
sleep 0.5

ECCE_GATEWAY_LOCKED=1 ECCE_REAP_QUIET=1 "$gw/ecce-gateway-reap" 2>"$work/err"
check "a dead session's broker file and folder go" "$(state "$dead")" gonegone
check "a folder whose file already went goes" "$(state testhost_00000000000dead1)" gonegone
check "a live session's file and folder are kept" "$(state "$live")" keptkept
check "a session younger than a minute is kept" "$(state "$young")" keptkept
check "another host's are kept" "$(state "$other")" keptkept
check "the sweep says nothing on stderr" "$(cat "$work/err")" ""
exit $fail
