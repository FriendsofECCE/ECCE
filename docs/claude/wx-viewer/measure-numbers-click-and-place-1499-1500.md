---
type: pitfall
title: "ChemSelection::handleEvent has already selected the atom behind a click before SGSelection looks at it; measure numbers are placed per picture"
area: wx-viewer
paths: [src/wxviz/viewer/SGSelection.C, src/viz/atomnodes/MeasureLabels.C, src/viz/atomnodes/AtomMeasureDist.C, tests/apps/builder_measure_label_test.py]
issues: [1499, 1500, 716]
---
- `SGSelection::handleEvent` first passes the event to `ChemSelection`, whose
  finish callback runs the Builder's mode command. A test for "what is under
  the mouse" after that call is too late: in Atom mode the atom behind a
  measured number got an open bond. `measureClick` therefore comes first and
  takes both the press and the release.
- The numbers are bitmaps drawn in the delayed pass. `MeasureLabels::announce`
  is called in the normal pass and starts a new list, `place` moves a number
  up or down by whole lines if one of the same picture is in the way. The
  moved place is what `getLabelPosition` returns, so clicks follow it.
- Script commands of the Builder: `labelclick dist|angle|torsion`,
  `measurelabels` (places of the numbers, number of atoms).
