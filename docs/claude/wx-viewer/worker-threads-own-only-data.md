---
type: rule
title: "A panel's worker thread owns only data; the panel polls it from a timer"
area: wx-viewer
paths: ["include/util/BackgroundWork.H", "src/util/genutil/BackgroundWork.C", "src/apps/builder/NModePanel.C", "src/apps/builder/MolSurfaceView.C", "src/apps/builder/DensityProfilePanel.C", "src/apps/builder/GmxAnalysisPanel.C", "src/apps/organizer/AllocationsDialog.C", "src/wxgui/wxdialogs/AddServerDialog.C"]
issues: []
---
Start work that a panel does not wait for with `BackgroundWork::start`, never
`std::thread(...).detach()`:

- the work captures copies and one `shared_ptr` to a job whose
  `std::atomic<bool> done` is set last;
- the panel keeps the same `shared_ptr`, looks at `done` from a `wxTimer` of
  its own, and drops the pointer when it closes or starts a newer job;
- no window, no `wxWeakRef` and no `wxTheApp` in the work. Copying a
  `wxWeakRef` changes the window's list of trackers without a lock, so it is
  a race even when the pointer is never used; `wxTheApp->CallAfter` after
  the program's end uses a null or destroyed object.

`CalcMgrApp::OnExit` waits one second for such work and then leaves with
`_exit()`, so that static objects are not destroyed under it.

A window that runs `Yield` while it waits keeps other windows as
`wxWeakRef`, on the GUI thread only. `ECCE_TEST_BACKGROUND_MS=300` slows all
such work, to close a panel meanwhile. `tests/backgroundwork` built with
`-fsanitize=thread` checks the shared state.
