---
type: pitfall
title: "wxGTK: children laid out but drawn at an old layout (stale GTK allocation); compare drawnRect, re-allocate with applyChildRects"
area: wx-viewer
paths: ["src/apps/builder/MoPanel.C", "src/apps/builder/BuilderScript.C", "src/wxgui/ewxClasses/ewxWindowUtils.C", "tests/apps/spin_panel_organizer_test.py"]
issues: [1598]
---
`wxWindow::SetSize` on GTK only stores a child's place in its parent's
`wxPizza` and queues a resize; the child is moved when the pizza is next
size-allocated. A resize queued while GTK is already allocating (a sizer
`Layout()` run from a `wxEVT_SIZE` handler) can be dropped, and later ones
then do not get through either. The children keep the allocation of an
earlier layout: `GetRect()` reports the new place, the screen shows the old
one. Newly shown children are allocated once and can land on the stale ones.

Seen in the MOs panel (#1598) only when the Viewer is opened from the
one-process Organizer (the manual walk's route): every child of the panel
was drawn 160 px above its laid-out place (the layout from before the pane
grew), and after Spin Density the Isovalue row, View Coefficients and the
field note were drawn over the spin tables, with the pane 400x450 and the
content 334, so it was not a lack of room (an earlier theory and fix,
b10ab22a2, were wrong). Standalone Builder tests never showed it.

- Overlap checks must compare `ewxWindowUtils::drawnRect(win)` (the GTK
  allocation in parent coordinates), not `GetRect()`. `paneloverlaps` in the
  Builder script does, and prints `BUILDER: drawn ...` for each control whose
  drawn and laid-out rectangles differ.
- `ewxWindowUtils::applyChildRects(win)` re-allocates every pizza under
  `win` whose children are stale; MoPanel calls it (`CallAfter`) after its
  size events, `reflow()` and `showMainView()`.
- Test the route the user takes: `tests/apps/spin_panel_organizer_test.py`.
