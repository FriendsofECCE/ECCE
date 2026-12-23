---
type: map
title: "Deformation density and Fukui functions are signed MoPanel field types from ComputeMoCmd::computeFieldView; the ions are found by name, once per calculation"
area: wx-viewer
section: "wxWidgets 3.2/GTK3, the 3D viewer, and C++ pitfalls"
paths: ["src/apps/builder/MoPanel.C", "src/viz/propsgcommands/ComputeMoCmd.C", "src/viz/propsgcommands/IsoSurfaceCmd.C", "include/tdat/Fukui.H", "src/dsm/edsiimpl/Series.C", "src/apps/organizer/CalcMgr.C", "tests/apps/fukui_panel_test.py"]
issues: [801, 802]
---
- **Keys and labels differ.** The key is `DEFORMATION_FIELD_TYPE` or
  `Fukui::nameOf(kind)`; the list shows the label in `surfaceFields`.
- **Two lobes, fixed colours.** `MoPanel::signedView` makes
  `getSurfaceColors` blue/red whatever the user's MO colours are, because the
  note names them. The two frontier views are squares and `densityLike`.
- **The ions are found by name** (`_electron_added`, `_electron_removed`, same
  folder), looked for once in `surfaceEntries` and again only when the panel
  reads its calculation anew: an ion finished while the panel is open shows
  after reopening. Renaming an ion loses it.
- **Why nothing was drawn** comes back in the command's `FieldComplaint`, a
  fact such as the orbital in `FieldFact`; both go to the note.
- **The box counts for a cached deformation grid.** Its grid is refined to
  0.1 A, so "larger than asked for" is valid, also after the panel enlarged
  the box of a surface cut at its faces.
