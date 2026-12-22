---
type: map
title: "PointNote.C names the scan/IRC point a panel's data belongs to; the panel list and the code rules are there"
area: wx-viewer
paths: ["src/apps/builder/PointNote.C", "src/apps/builder/PropertyPanel.C", "src/apps/builder/KeyValuePropertyPanel.C", "src/apps/builder/XYPlotCanvas.H", "tests/apps/path_point_notes_test.py"]
issues: [1231, 549, 751]
---
- `PropertyPanel` calls `updatePointNote(this)` after a build or refresh, so a
  panel needs no code of its own. `describesOnePoint()` lists the classes that
  get the line; a new panel with one structure's data must be added there.
  The panel's top sizer must be a vertical `wxBoxSizer`, else no line appears.
- The orbital panels (MOs, MO Diagram, Density Map, Density Profile) place
  the same control themselves (`addOrbitalPointNote`).
- Whose data it is: ORCA prints charges and moments of an IRC once, at the TS;
  ECCE-QM and Gaussian 16 leave those of the end computed last, found by
  comparing TE with the two end energies (2e-5 hartree, the rounding of
  Gaussian's path summary). Equal ends give no number. Frequencies of an IRC
  job are the TS's for every code. A scan's are the last point's.
- Read path properties through `ResultsFromCalc::property()`: it puts an IRC in
  path order, `getProperty()` returns the run order.
- `Energy Gradient` panels get no line: which IRC point's gradient a code
  prints last has not been settled.
- Density of States reads results.h5, which has the final orbitals only.
