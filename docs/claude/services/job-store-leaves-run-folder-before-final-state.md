---
type: pitfall
title: "The job store is done with the run folder, and has stored the reason, before it stores the final state"
area: services
section: "Pitfalls"
paths: ["src/comm/commxt/JobStore.C", "tests/launch/rerun_at_once_test.py"]
issues: []
---
Reset for Rerun and Launch are allowed the moment the state is final, and a
new launch puts its monitor files (`eccejobmonitor*`, `*.desc`) in the same
run folder at once. `cleanup()` therefore, in this order: records
`runStatusReason`, then `leaveRunFolder()` (stopStream, `updateRunFolderCopy`,
the `rm -f eccejobmonitor ... *.desc`, closes the login), and only then
`endStateStore`. The other way round the old store's rm took the new job's
files: the new monitor died and the job parked as Waiting ("Job monitor has
died"), stayed Submitted on a data server, and a reader could see
Unsuccessful with an empty reason. Only under load, since the window was
short.

- The run-folder copy is staged before the state is stored, so
  `updateRunFolderCopy` passes the end state to `RunFolderCopy::stage`.
- What still follows the state touches no run folder: the run-log line,
  reaction-study reset, `WaitingJobs`, the closing log tag.
- This holds in every deployment mode, since the store itself orders it; the
  Organizer's `WaitingJobs::watched` wait (Reconnect, Move) sees only stores
  started from this client.
- Test: `ctest -R launch_rerun_at_once` makes the store's rm slow through the
  session PATH so the order shows every time.
