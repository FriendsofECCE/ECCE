---
type: map
title: "What runs before the first ssh call of a start, and where it can wait (#1300)"
area: services
paths: ["packaging/ecce.in", "packaging/gateway/ecce-session-lib.sh", "CMakeLists.txt", "src/apps/gateway/GatewayApp.C", "src/apps/organizer/CalcMgrApp.C", "src/apps/organizer/CalcMgr.C", "src/comm/rcommand/DirectTransport.C", "tests/apps/ssh_connect_async_test.py", "tests/apps/start_first_ssh_test.py"]
issues: [1300, 1272, 1303, 372, 1097]
---
`ECCE_SSH_TIMING=1 ecce` writes a line for each step, all on the clock of the
`ecce` script (`ECCE_SSH_TIMING_START`). In order, with what can wait:

1. `ecce`: `ecce-first-start` (a question to the user on a first start), then
   `ecce-one-instance`.
2. `ecce-gateway` wrapper: `ecce-gateway-start` (session lock; broker socket,
   up to 10 s in 0.25 s steps; a remote broker's port, up to 10 s), then
   `ecce-dataserver-start` when a data server is used.
3. Gateway: data server and user checks (a login dialog on a central server),
   the broker connection, left-over notices (modal), then the request for the
   Organizer: 100 ms for a running one to answer.
4. `ecce-organizer` wrapper: the scripts of step 2 again, which find all running.
5. Organizer, before its window: the tree's own roots (HTTP with a data
   server) and `RunMgmt::registerLocalMachine`, whose `gethostbyname` waits
   for the resolver when the host name is not in `/etc/hosts`.
6. Window shown, then `CalcMgr::connectSshAtStart`.

- The connect used to be queued with `CallAfter`, in one loop with the added
  ECCE servers. Each of those opens a modal login dialog, so an SSH folder
  waited until the user had answered it. A key login needs no user: keep the
  two apart, and SSH first.
- Not before `Show()`: ssh may ask for a password at once. Steps 1-5 therefore
  always precede the first ssh call.
- An ssh prompt and an ECCE server's login dialog can now be up together. They
  belong to different processes, so neither blocks the other.
- GTK's wait for a desktop portal (#372, #1097) is 25 s for each program that
  meets it, and falls before `toolkit started` or in the building of the
  window. A shorter gap is something else.
- `EPOCHREALTIME` in bash has the locale's decimal sign (a comma in Swedish):
  strip every non-digit, not the point.

Tests: `apps_ssh_connect_async`, case "early" (window to ssh), and
`apps_start_first_ssh` (wrapper start to ssh, with the table of steps).
