---
type: pitfall
title: "The energy axis has a minimum span; fitted to its levels it magnifies any splitting"
area: mo-diagram
paths: ["include/tdat/MoAxis.H", "src/apps/builder/MoDiagramCanvas.H"]
issues: [1126]
---
He2 at 3 Angstrom looked strongly split in the model column although the model
is right (0.079 eV, calculation 0.097 eV; 12 eV at 1 A, 1.2 eV at 2 A): the
axis was fitted to the two levels, so any splitting filled the plot. Both axes
(model, calculation) now cover at least `MoAxis::MIN_SPAN`, and the gap
compression has a floor (`MIN_CAP`), since a median gap set by near-degenerate
pairs magnified those pairs. `openRows()` still parts such levels by a row or a
sketch height, so the drawn distance has a floor in pixels.
The dumps of tests/modiagram hold no pixels and cannot see any of this;
modellabels_test measures the share of the axis.
