---
type: pitfall
title: "wxGrid draws a selected row grey without the focus but keeps the white text of the focused state: every selecting grid needs readableSelection()"
area: wx-viewer
paths: [src/wxgui/ewxClasses/GridSelection.C, src/wxgui/ewxClasses/ewxGrid.C, tests/apps/grid_selection_test.C]
issues: []
---
`SetSelectionBackground` is used only while the grid has the focus; without it
wx draws `wxSYS_COLOUR_BTNSHADOW` whatever was set, and the text in
`GetSelectionForeground()`: contrast 1.7 in Adwaita. `readableSelection(grid)`
changes the foreground with the focus. `ewxGrid` calls it; a plain `wxGrid`
with selectable rows must call it after its constructor.
