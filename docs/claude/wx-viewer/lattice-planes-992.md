---
type: map
title: "Lattice planes (#992): a node under SGContainer rebuilt with the cell images; see-through needs the blend switch; hidden when the panel closes"
area: wx-viewer
paths: [include/util/LatticePlane.H, src/util/chemutil/LatticePlane.C, src/viz/nodes/LatticePlanes.C, src/apps/builder/LatticePlaneBox.C, src/apps/builder/PBC.C, src/apps/builder/BuilderDisplayHooks.C, src/wxgui/wxdialogs/DiffractionDialog.C, tests/apps/plane_test.py]
issues: [992]
---
- The clipping is pure (`LatticePlane::clip`: the plane meets the 12 edges of
  the unit cube in fractional coordinates, corners sorted by angle in the
  plane); `LatticePlanes` draws it. `SGContainer::updateCellImages` rebuilds
  it, so a cell change moves the planes. The specs (h k l, family) live in the
  container, one list per structure.
- Transparency: `Builder::applyPolyhedraTransparency` switches the render area
  to blending when polyhedra are shown OR the current structure has plane
  polygons (event `LatticePlanesChanged`); without it stipple leaves the far
  side of a see-through polygon patchy.
- The box sits in the Periodic Builder panel and follows its `wxEVT_SHOW`: the
  planes are kept but not built while it is hidden. A tab switch that hides the
  panel therefore also hides them.
- The face planes (100 with offset 0 and 1) are drawn twice for a family; they
  coincide with the cell faces by design.
- `specs()` returns the container's own list: a setter that clears before it
  copies loses the planes when handed it back, as closing the panel does.
- `LatticePlaneBox` must not touch the scene in its constructor: the panel is
  connected later. `PBC::refresh` (every opening) fills the list and the
  formula-unit text; `SiteBox` reads the scene only on a button.
- Every place that makes a `DiffractionDialog` for the user needs
  `setPlaneHandler`, else "Show plane" does nothing. A pane opened from code goes
  through its Tools menu entry, which also switches the tab and draws the cell.
