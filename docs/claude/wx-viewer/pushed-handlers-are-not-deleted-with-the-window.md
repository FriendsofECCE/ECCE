---
type: pitfall
title: "wx deletes no handler attached to a window: SetEventHandler leaks it and makes PopEventHandler refuse (#1136)"
area: wx-viewer
paths: ["src/apps/organizer/MDTaskPanel.C", "src/wxgui/wxtools/FlatBitmapButton.C", "src/wxgui/wxtools/ForwardMouseEventHandler.C"]
issues: [1136]
---
- Neither `PushEventHandler(new H)` nor `SetEventHandler(new H)` hands H to
  the window: destroying the window leaves H allocated. Pop it
  (`PopEventHandler(true)`) or `RemoveEventHandler(h); delete h;` in the
  owner's destructor, before the children go.
- `SetEventHandler` also leaves the window out of the chain (its own
  handlers never run) and gives H no "next" handler, so a later
  `PopEventHandler(true)` refuses and the handler leaks anyway. Attach with
  `PushEventHandler`.
- Deleting a child that carries a pushed handler (FlatBitmapButton::SetBitmap
  replacing its bitmap) leaks that handler too: pop it first.
- `livecount` (ToolTabs hook) reports `LiveCount` classes;
  ForwardMouseEventHandler and MDTaskPanel are counted. Tests:
  scenario H of tests/apps/monolith_campaign_test.py, tests/apps/mdtask_handlers_test.py.
