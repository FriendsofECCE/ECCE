---
type: pitfall
title: "A wxListCtrl filled row by row holds the GUI thread on a large system: use wxLC_VIRTUAL"
area: wx-viewer
paths: [src/wxgui/wxdialogs/DiffractionDialog.C, tests/apps/diffraction_large_table_test.py]
issues: []
---
- `InsertItem`/`SetItem` on a report-mode list measure each cell's text (a
  wxClientDC and a pango layout per call). The powder reflection table of a
  solvated MD box (33k atoms, a large cell) has tens of thousands of lines:
  filling it when ecce-xrd finished took 10-15 s on the GUI thread.
- It looked like a slow Properties panel: the Diffraction pane, opened earlier,
  finished about 40 s after the Viewer opened, and whichever panel was clicked
  then waited. eu-stack of the main thread named
  `DiffractionView::processEnded` > `calculatePowder` > `wxGenericListCtrl::SetItem`.
- The table is now a virtual list (`ReflectionList`, text from `p_lines`);
  `SetItemCount` replaces `DeleteAllItems` and the per-row inserts. Any table
  whose row count grows with the system size should be virtual too.
- Test: `apps_diffraction_large_table` (`xrd table` reports rows, listed, virtual).
