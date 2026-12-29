---
type: pitfall
title: "wxAuiManager::Update() shows folded panes' windows and draws at once, before GTK has placed them: stale boxes over the viewer (the Builder save flash, #1576)"
area: wx-viewer
paths: ["src/apps/builder/Builder.H", "src/apps/builder/BuilderPanels.C", "src/apps/builder/Builder.C", "src/wxgui/ewxClasses/ewxWindowUtils.C", "tests/apps/builder_save_flash_test.py"]
issues: [1576]
---
`wxAuiManager::Update()` calls `Show()` on the window of every shown docked
pane, folded ones too. A folded pane is one AUI gives a 1 px high slot,
and the Builder hides its window again after each layout. Inside the same
call, AUI then calls `Refresh()` + `Update()` on each pane it moved. On
GTK, `wxWindow::Update()` draws straight away, before GTK has run its
layout, so the folded windows were drawn at their last GTK allocation, or
at the frame's corner if they had never been allocated. The hide came
about 100 ms later. On GNOME a compositor frame caught the result: a grey
box over the viewer (the folded Symmetry panel, 324x105 at an old place;
GTK3 cuts it out of the native GL window) and a box at the top left
holding the folded Log's last line. A floating Log is in another window,
so it never flashed.

Seen on save and open of a Ready calculation: the save turns it Created,
and the state message (`urlStateMCB` → `updateUI` → `updateReadOnly` →
`updatePanes`) runs an Update() just after the save. In Xvfb the Created
saves draw the same boxes. Found with the `-gtk.txt` trace (call stacks;
resolve the `builder(+0x...)` frames with `addr2line -f -C -e
build/<sha>/bi/builder`).

Fix: `BuilderAuiManager::Update()` freezes the managed window (except on
MSW, where `BuilderRedrawHold` handles it), runs wxAUI's Update(), then
hides the folded windows (`setAfterUpdate` → `hideFoldedWindows()`)
before the thaw. wxAUI's own internal Update() calls are not covered,
because the method is not virtual.

Probes: `ECCE_PAINT_WATCH=<file>` logs each child that GTK draws while wx
has it hidden, or at a place or size that wx did not give it.
`savewatch <name> [ms]` saves through Ctrl+S, takes a picture at each
stage and writes `<name>-gtk.txt`: every GTK allocate, map, show and draw
from the save until the next savewatch, with the call stack for the first
emission of each kind. The trace keeps labels, not window pointers: property panels are rebuilt after a save, and a stale pointer crashed it. Test: `apps_builder_save_flash`. It ignores offsets
of 4 px or less (GTK keeps a panel at its minimum height).
