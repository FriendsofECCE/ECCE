---
type: pitfall
title: "The Ctrl-to-dock rule (#1215) stranded the Log: its place is the bottom, and nothing put it back in a running Builder (#1579)"
area: wx-viewer
paths: ["src/apps/builder/Builder.H", "src/apps/builder/Builder.C", "src/apps/builder/BuilderPanels.C", "tests/apps/builder_log_home_test.py"]
issues: [1579, 1215, 53]
---
`BuilderAuiManager::ProcessDockResult` docks a floating panel without Ctrl
only on the right (#1215). Every other pane lives on the right, so a
drag always brought it back; the Log lives at the bottom in the
one-column layouts, so a detached Log dropped there stayed floating, and
a Log docked on the right had no way back. `applyGeometry` forces the Log
to the bottom only when a layout loads, which is why reopening the
Builder fixed it. Tools > Dock Floating Panels docks a pane on the side it
last had, so it did not help a Log that had been docked right.

Fix: a per-pane home side (`setHomeSide`, set in `applyGeometry`: bottom in
the column layouts, right in Classic) also docks without Ctrl, in the drop
and in the drag preview; and **View > Put Log Back** (`OnViewLogHome`)
docks the Log through `placeLog`, the same placement a load uses, without
touching other panes. A menu item is needed anyway: dragging is unreliable
on GTK and impossible on Wayland (#53).
