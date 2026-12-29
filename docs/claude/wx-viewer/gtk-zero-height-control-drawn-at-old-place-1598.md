---
type: pitfall
title: "wxGTK: a control a sizer gives 0 px keeps its old allocation and is drawn there; GetRect() says 0 high (use ewxWindowUtils::drawnRect)"
area: wx-viewer
paths: ["src/apps/builder/MoPanel.C", "src/apps/builder/BuilderScript.C", "src/wxgui/ewxClasses/ewxWindowUtils.C", "tests/apps/spin_panel_test.py"]
issues: [1598]
---
`wxPizza::size_allocate_child` (wx 3.2, src/gtk/win_gtk.cpp) returns early when
the width or height is <= 0. A control the sizer squeezes to nothing keeps its
previous GTK allocation and stays visible at its previous position, while
`GetRect()` reports the new 0-px rectangle.

A wxBoxSizer that gets less height than its `CalcMin()` does not overlap
anything by wx rectangles: it truncates the items at the end to 0. On screen
they then sit on whatever took their old place. In the MOs panel (#1598) the
Isovalue row, View Coefficients and the field note were drawn on the spin
density tables, because `MoPanel::reflow()` asked the pane for the hidden
orbital table's minimum less than the sizer needed.

- Never ask a pane for less than the panel sizer's `CalcMin()`, less a view
  that is shown and can really shrink.
- Overlap checks must compare `ewxWindowUtils::drawnRect(win)` (the GTK
  allocation in parent coordinates), not `GetRect()`. `paneloverlaps` in the
  Builder script does, and prints `BUILDER: drawn ...` for each control whose
  drawn and laid-out rectangles differ.
