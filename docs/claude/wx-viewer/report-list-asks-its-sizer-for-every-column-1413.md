---
type: pitfall
title: "A wxListCtrl in report mode asks its sizer for the sum of its columns, so a wide table widens the whole dock column (#1413)"
area: wx-viewer
paths:
  - src/apps/builder/EnsemblePropertyPanel.C
  - src/apps/builder/Builder.C
  - tests/apps/poses_pane_width_test.py
issues: [1413, 843]
---
A `wxListCtrl` created with `wxLC_REPORT` and `wxSize(-1, h)` has no explicit
minimum width, so its effective minimum is its best size, and wxGTK's generic
list control computes that as the sum of every column it has. The Poses panel's
columns (thumbnail, rank, score, RMSD, contacts) come to about 800 px, and a
panel that then calls `GetSizer()->SetSizeHints(this)` hands that number on as
the panel's own minimum.

`Builder::contentMinWidth()` caps what it puts in `wxAuiPaneInfo::MinSize` at
`PANE_WIDTH_MAX` (600), but **the cap does not help**: AUI lays a docked pane
out through a sizer that holds the pane's window, so the window's own minimum
is a second floor underneath it. A panel that asks for 800 gets 800, whatever
the pane info says, and the 3-D viewer gets what is left.

So a property panel must keep its own minimum modest and let the parts that do
not fit scroll or wrap:

- an explicit `SetMinSize()` on each report list (it scrolls sideways; the
  columns keep their widths),
- `wxWrapSizer` for a row of buttons (the pattern of #843: `MoGUI`, `IRCPanel`,
  `ThermoPanel`),
- `Wrap()` on every `wxStaticText` note, redone from the stored label on
  `wxEVT_SIZE`,
- no `SetSizeHints()` on the panel: `createPropertyPanel()`'s
  `SetMinSize(400, -1)` is the intended floor and `SetSizeHints()` silently
  replaces it.

`ECCE_PANEL_METRICS=<file>` writes one line per pane with `need` (what the
panel's sizer asks for) and `have` (what it got), which is how the numbers
above were measured; `tests/apps/poses_pane_width_test.py` fails if the pane
takes more than 45% of the window or leaves the viewer under half of it.
