---
type: pitfall
title: "The Organizer's window, and its calculations, can be gone after every wait for a machine"
area: services
paths: [src/apps/organizer/CalcMgr.C, src/apps/organizer/ReconnectSelected.C, src/apps/organizer/ReconnectSelected.H, src/comm/commtools/RunMgmt.C, src/comm/commxt/JobCatchUp.C, src/comm/commxt/JobParser.C, src/wxgui/comm/WxCalcImport.C]
issues: [780, 628]
---
A wait handles events, so a session end in it deletes `CalcMgr`, its dialogs
and the tree. Returning false was not enough: `RunMgmt::terminate` and
`JobCatchUp::reconnect` wrote to the calculation after it, and work that ended
in the same turn as the window even returned true.

- Wait through `CalcMgr::waitFor`. `Wait::login()` and `Wait::remote()` leave
  the action by a throw, so code in `src/comm` needs no check of its own; do
  not swallow it there with `catch (...)`.
- `waitFor` false: return without touching `this`. Every caller up the stack
  that goes on afterwards checks a `wxWeakRef<CalcMgr>` it made before.
- `p_x = f()` reads `this` after `f`: take the result in a local first.
- `stopOldMonitor` waits too, and its false can mean the same.
- A reconnect left while the monitor is copied is put back in `WaitingJobs`,
  so that the next session takes the job up.
- Make nothing in the data store before a wait: there is no cleaning up after
  it. The standalone Builder ends its process inside the wait, so no `catch`
  there runs. An import makes its calculation after the last read (#628).
- Work given to `runRemote` may throw: the wait ends, the result is false and
  `problem` says why.

Tests: `wait-window`, `apps_import_cancel_organizer|builder`, and "tail" and "clean" of
`tests/apps/login_wait_notices_test.py`.
