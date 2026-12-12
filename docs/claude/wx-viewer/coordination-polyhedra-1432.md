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
- Hull: incremental triangulated hull, then neighbouring triangles merged
  while within 0.02 A of the seed's plane. The earlier brute force over
  triples kept overlapping polygons on faces puckered by about the
  tolerance (V - E + F = 1). `convexhull_test` checks Euler and two-manifold
  on 2000 puckered shells.
- Transparency: switching on, and start-up with polyhedra on, request
  SCREEN_DOOR (peeling on Coin hardware GL) and
  `setBlendInsteadOfStipple(true)`: where the render area would stipple
  (software GL, no alpha, slow-scene fallback) it uses SORTED_OBJECT_BLEND.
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
