---
type: pitfall
title: "A session's broker state is a file and, on Windows with mosquitto, a folder: the reap sweep treats them as one"
area: services
paths: [packaging/gateway/ecce-gateway-reap, packaging/windows/ecce-broker-win, tests/session/broker_state_reap.sh]
issues: [1318]
---
`ecce-broker-win` (Windows, `ECCE_BROKER=mosquitto`) keeps its mosquitto in
`~/.ECCE/broker_<key>.d` beside the `broker_<key>` file. The sweep's
`broker_<host>_*` glob matches both, but the live list holds only file
names and it removed with `rm -f`, so the folder of a dead session was
never removed and a live session's was tried on every sweep ("Is a
directory" on stderr). The sweep now maps `<key>.d` to `<key>`, keeps
both while the session lives or while anything in either is younger
than a minute, and removes with `rm -rf`. Linux and macOS write no
folder (eccebroker and the per-user mosquitto have only the file; their
socket folders under `$XDG_RUNTIME_DIR` have their own probe sweep).

Windows itself never runs the sweep: `ecce-gateway-start` returns (or
execs `ecce-broker-win`) before step 0 there, which has no flock or
/proc. A crashed Windows session's leftovers are removed only by a later
`ecce-broker-win start` with the same key, which a new session never has,
so on Windows they still pile up until the sweep runs there. Test:
`ctest -R session-broker-state-reap`.
