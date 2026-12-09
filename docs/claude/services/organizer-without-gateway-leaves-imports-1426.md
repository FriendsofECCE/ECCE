---
type: pitfall
title: "An Organizer started without the gateway leaves its import job stores running at Quit (#1426)"
area: services
section: "Pitfalls"
paths: ["tests/releaseround/run_round.py", "src/apps/organizer/CalcMgr.C", "src/apps/gateway/Gateway.C", "src/comm/commxt/JobStore.C"]
issues: [1426, 1094, 185]
---
On Linux the Organizer's Quit sends no `ecce_quit` (only on macOS, or when
it hosts the broker, `CalcMgr::finishQuit`); the gateway sends it when the
last app of the session is gone (`GatewayApp::checkSessionEnd` ->
`Gateway::quit` -> `notifyExit`). An import or re-parse store fails and
exits on that message (#1094); live job stores keep running by design.

Tests that start `ecce-organizer` directly (tests/apps, the release round)
run no gateway, so an import outlives the Organizer: W4's General Chemistry
set parses the nacl-dissolving GROMACS trajectory for minutes, through W5
and W6. Through `ecce` the same import ends within ~10 s of Quit. A
process check after Quit must therefore count only the processes of its
own Organizer (`ECCE_TEST_ORGANIZER` in the environment), not every process
of the round's `ECCE_LOCAL_DATA`.
