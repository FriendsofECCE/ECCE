---
type: rule
title: "A list cell longer than its column is fitted with a \"+n\" tail, not left to be cut (#1418)"
area: wx-viewer
paths:
  - src/apps/builder/EnsemblePropertyPanel.C
issues:
  - 1418
---

`wxListCtrl` cuts a cell at the column edge, mid-word and with no sign that
anything follows: the Contacts column held up to 14 residues in 360 px and
ended every row inside a residue name, so the reader learnt neither how many
residues there were nor that the list went on.

Where a cell is longer than any sensible column by design, build it to the
width the column has now: drop whole items from the end until the text fits
`GetColumnWidth(col) - padding` as `GetTextExtent` measures it, and append
`+<n>` for the items left out (the count is part of what has to fit). Keep
the full text for the cell's tooltip and for anything a script or an export
reads - `contactCell` stays whole, `contactCellFitted` is what is drawn.

The fit has to be redone when the width changes: bind
`wxEVT_LIST_COL_END_DRAG` and re-set the cells from `CallAfter`, since the
new width is not in place while the event is being handled. Remembering the
width the user dragged to (a static, for the session) is worth it: a pose
table is opened again and again, and a column that forgets undoes the drag
every time.
