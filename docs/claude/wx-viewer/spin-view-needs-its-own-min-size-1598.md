---
type: pitfall
title: "The MOs panel's scrolled spin view needs an explicit minimum height, or its content decides it and the panel's controls land on the tables (#1598)"
area: wx-viewer
paths: [src/apps/builder/MoPanel.C, tests/apps/spin_panel_test.py]
issues: [1598]
---
A wxScrolledWindow with no minimum takes its sizer's content as its minimum
(the best size), which changes whenever the tables are refilled while the
panel's own sizer still holds the old figure. In a short pane the Isovalue
row, View Coeff... and the field note were then drawn over the spin tables.
`p_spinView` has a fixed 120 px floor and `showMainView()` calls `reflow()`
when the view appears. `spin_panel_test.py` opens the view in a 1000x560
window and fails on any `paneloverlaps` finding.
