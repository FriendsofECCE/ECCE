---
type: pitfall
title: "A session's broker state is a file and, on Windows with mosquitto, a folder: the reap sweep treats them as one"
area: services
paths: [packaging/gateway/ecce-gateway-reap, packaging/gateway/ecce-session-lib.sh, packaging/windows/ecce-broker-win, tests/session/broker_state_reap.sh]
issues: [1318]
---
`ecce-broker-win` (Windows, `ECCE_BROKER=mosquitto`) keeps its mosquitto in
`~/.ECCE/broker_<key>.d` beside the `broker_<key>` file. The reaper's
`broker_<host>_*` glob matched both, but its live list holds only file
names and it removed with `rm -f`, so a dead session's folder was never
removed and a live one's was tried on every sweep ("Is a directory").

Windows never runs the reaper: `ecce-gateway-start` returns (or execs
`ecce-broker-win`) before its sweep step there, having no flock or /proc.
So `ecce-broker-win start` sweeps first, before making its own state.

Both use `ecce_reap_broker_state LIVE` (ecce-session-lib.sh): `<key>.d`
maps to `<key>`, the pair is kept while LIVE says so or while anything in
either is under a minute old, else removed with `rm -rf`. Only this
host's prefix in the user's own `.ECCE`, so a central install's or a
shared broker's state is never reached.
- reaper: live = a session program is alive (lease or /proc).
- ecce-broker-win: live = the session being started, a file with no
  folder (the Organizer's own broker #990, a `-remote` or SharedBroker
  session: not judged here), or a folder whose mosquitto runs. That is
  checked by its Windows pid, `<key>.d/mosquitto.winpid` (written at start
  from `/proc/<pid>/winpid`), with `tasklist` filtered to mosquitto.exe:
  MSYS kill/ps do not see a native process another shell started. No
  winpid file (an older version's folder): never removed, since its MSYS
  pid proves nothing and age does not establish a session's death (a live
  broker's files do not change); the user removes those by hand.
  `ECCE_BROKER_PID_PROBE` replaces the tasklist probe (tests only).

Linux and macOS write no folder (eccebroker and the per-user mosquitto
have only the file). Test: `ctest -R session-broker-state-reap`, which
runs both sweeps (`ecce-broker-win sweep` with a stand-in probe) on Linux.
Not yet run on a Windows machine.
