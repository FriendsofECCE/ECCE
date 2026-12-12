---
type: map
title: "Coordination polyhedra (#1432): rebuilt with the cell images plus five paths that skip them; the info hook must not rebuild; periodic search in a reduced basis"
area: wx-viewer
paths: [src/viz/nodes/CoordPolyhedra.C, src/apps/builder/PBC.C, src/viz/sgcommands/TwoDMoveCmd.C, src/wxviz/viewer/SGContainerManager.C, src/wxviz/viewer/VizRender.C, src/inv/wxinv/SoWxRenderArea.C, src/apps/builder/BuilderDisplayHooks.C, src/apps/builder/Builder.C, include/viz/CoordPolyhedra.H, src/util/chemutil/ConvexHull.C, include/util/ConvexHull.H, src/viz/sgcommands/SGContainer.C, src/apps/builder/DisplayPanel.C, src/apps/builder/SurfaceStyle.C, src/apps/builder/BuilderScript.C, tests/apps/polyhedra_test.py, tests/util/convexhull_test.C]
issues: [1432]
---
`CoordPolyhedra` owns the `polyhedra` separator under `SGContainer`'s main
separator and `imagesRoot()` (the boundary copies) under `latticeswitch`.
`SGContainer::updateCellImages` calls `updatePolyhedra` first, so every path
that refreshes the cell images (`touchChemDisplay`, `touchLattice`) moves
the polyhedra too. Paths that move or change things WITHOUT those, each
given its own call: `TwoDMoveCmd` (mouse drag: only `frag->touch()`),
`SGContainerManager::loadAtomColors` (colour scheme), `touchLattice` with
no lattice (PBC Delete returned early), selection undo/redo
(`SelectCmd::undo`/`UnselectCmd::undo` publish nothing; `Builder::OnUndoClick`
/`OnRedoClick` call `refreshSelectionPolyhedra`) and `SelectionChanged`.

- Test hooks must not repair what they inspect: `polyhedra info` reads
  `SGContainer::polyhedraDrawn()` and never rebuilds. An earlier version
  rebuilt on `info`, and the movement/undo/selection tests passed with every
  refresh removed.
- Hiding the cell rebuilds nothing; `polyhedraDrawn()` counts the copies
  only while `latticeswitch` is on, and the switch hides them on screen.
- Settings are process-wide (`CoordPolyhedra::setSettings`), stored by
  `SurfaceStyle` in `wxbuilder.ini` as `Display/Polyhedra*`. A change
  publishes `PolyhedraChanged`; every Builder's `eventMCB` re-reads its panel
  fields (`DisplayPanel::syncPolyhedra`), rebuilds and sets transparency. A
  panel that applies its own stale fields would overwrite another tab's
  change, so `script()` syncs first.
- Ligands: bonded atoms for a molecule; the per-element cut-off for a centre
  without bonds and for every centre of a periodic structure, because ECCE
  bonds do not cross a cell face. The search uses a pairwise-reduced basis
  of the (replicated) cell, nearest image, then `floor(cut/height + 1/2)`
  more cells per reduced axis. Without the reduction a skewed cell
  (b = 4a + (0,2,0)) needs images four cells away. Shells over
  `MAX_LIGANDS` (24) are skipped and counted as `oversized`.
- Hull: incremental triangulated hull with EXACT orientation tests on
  coordinates snapped to scale/2^20 (`__int128` determinant). With a
  floating-point test, a point 1e-6 off a flat face (CIF rounding, rotated
  shells with face centres or edge midpoints) sees one triangle of the face
  but not its coplanar twin, and the surface tears. Then triangles are
  merged while within 0.02 A of the largest seed's plane; slivers join by
  distance alone. A merged group whose outline is not one convex loop is
  cut into convex pieces (Coin draws faces with `SoShapeHints::CONVEX`).
  Checking convexity per added triangle is wrong: a square split through
  its centre is concave half-way through. `convexhull_test` checks
  two-manifold, Euler, outward and convex on puckered, rotated and rounded
  shells.
- Image search: images are walked from the nearest outward and stop at the
  25th ligand; walking the whole range first meant ~8e9 steps for a
  0.01 A cell at Ti=10. Range uses `ceil`, not `floor`.
- Transparency: while polyhedra are shown, `setBlendInsteadOfStipple(true)`
  makes the render area draw an additive request (MoPanel/QuadPolePanel ask
  for DELAYED_ADD as they lose focus; it makes faces vanish on white) as
  SCREEN_DOOR, and an unpeeled SCREEN_DOOR (software GL, no alpha,
  slow-scene fallback) as SORTED_OBJECT_BLEND. No request is forced, so an
  ESP map's SORTED_OBJECT_BLEND stays; off again (Reset publishes
  `PolyhedraChanged` too) the panels' own requests apply.
- `polyhedraSettingsChanged` rebuilds every scene graph in the Builder's
  `SGContainerManager`: `setContext` back to an open calculation shows its
  scene graph as it was left.
- Thumbnails (`VizRender::thumbnail`, the Builder's on Save) disable the
  polyhedra (`setPolyhedraEnabled(false)`).
- Pitfall: the Display panel fills its controls in `refresh()`, which runs
  when it is shown; `syncPolyhedra()` at construction lets a script use them
  before that. A CIF imported by `ECCE_BUILDER_SCRIPT` has its cell hidden
  and, with bonds, a centred box: `pbc center off`, `pbc showlattice on`.
- Hooks: Builder script `polyhedra on|off|centres ..|cutoffs ..|info`,
  `info`, `translate X Y Z [selected]`, `emptyclick`, `pbc
  center|showlattice on|off`; scene `display polyhedra ...`. Tests:
  `apps_polyhedra_{octahedral,silicate,perovskite,skewed}`, `convexhull`.
