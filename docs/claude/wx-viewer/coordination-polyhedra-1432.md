---
type: map
title: "Coordination polyhedra (#1432): rebuilt with the cell images plus the paths that skip them; test hooks read the attached scene; exact snapped hull; pruned periodic search"
area: wx-viewer
paths: [src/viz/nodes/CoordPolyhedra.C, src/apps/builder/PBC.C, src/viz/sgcommands/TwoDMoveCmd.C, src/wxviz/viewer/SGContainerManager.C, src/wxviz/viewer/VizRender.C, src/inv/wxinv/SoWxRenderArea.C, src/apps/builder/BuilderDisplayHooks.C, src/apps/builder/Builder.C, src/apps/builder/TrajectoryPanel.C, src/viz/sgcommands/SelectCmd.C, src/wxviz/viewer/SGViewer.C, include/viz/CoordPolyhedra.H, src/util/chemutil/ConvexHull.C, include/util/ConvexHull.H, src/viz/sgcommands/SGContainer.C, src/apps/builder/DisplayPanel.C, src/apps/builder/SurfaceStyle.C, src/apps/builder/BuilderScript.C, tests/apps/polyhedra_test.py, tests/util/convexhull_test.C]
issues: [1432]
---
`CoordPolyhedra` owns the `polyhedra` separator under `SGContainer`'s main
separator and `imagesRoot()` (the boundary copies) under `latticeswitch`.
`SGContainer::updateCellImages` calls `updatePolyhedra` first, so every path
that refreshes the cell images (`touchChemDisplay`, `touchLattice`) moves
the polyhedra too. Paths that move or change things WITHOUT those, each
given its own call: `TwoDMoveCmd` (mouse drag) and
`TrajectoryPanel::ReadStep` (MD playback without Recompute Bonds), which
only `frag->touch()`; `SGContainerManager::loadAtomColors` (colour
scheme); `touchLattice` with no lattice (PBC Delete); selection changes
(`SelectionChanged`, `OnUndoClick`/`OnRedoClick`, and `Builder::execute`
next to its `setSelection`, since `SelectCmd` used to compare only counts
and Invert Selection on exactly half published nothing).

- Test hooks must not repair or trust what they inspect. `polyhedra info`
  reads `polyhedraDrawn()` (never rebuilds; copies count only while
  `latticeswitch` is on) and `polyhedraScene()`, a search action over the
  container that follows switches as drawn and reports the face sets it
  reaches, their vertices, and the first one's world centre and mean vertex
  distance. `polyhedra_test.py` checks every step's report against it, so
  geometry left detached fails although the bookkeeping is right.
- Settings are process-wide (`CoordPolyhedra::setSettings`), stored by
  `SurfaceStyle` in `wxbuilder.ini` as `Display/Polyhedra*`. A change, Reset
  included, publishes `PolyhedraChanged` (value `valid` or `unread`); every
  Builder re-reads its panel (`syncPolyhedra`), rebuilds every scene graph
  in its `SGContainerManager` (a `setContext` back to an open calculation
  does not rebuild) and sets transparency. A panel's own unreadable cut-off
  stays, red, until edited, reset, or replaced by a valid change elsewhere.
  `script()` syncs first, or a stale tab would overwrite another's change.
- Nubs (atomic number `TPerTab::nubAtom()`, the open valences on a bare
  Builder atom) and ghosts (0) are neither centres nor ligands; a bare
  tetrahedral Si drew a tetrahedron of its Nubs.
- Ligands: bonded atoms for a molecule; the per-element cut-off for a centre
  without bonds and for every centre of a periodic structure, because ECCE
  bonds do not cross a cell face. Search: a pairwise-reduced basis of the
  (replicated) cell, ordered shortest first and orthogonalised, then the
  images inside the cut-off sphere enumerated level by level (Fincke-Pohst:
  the radius left after the outer shifts bounds the next), each level from
  the nearest outward, stopped at the 25th ligand (`MAX_LIGANDS`; larger
  shells are `oversized`). Without the reduction a skewed cell
  (b = 4a + (0,2,0)) needs images four cells away. A box bound per axis is
  not enough: in a 0.001 x 0.001 x 30 A cell an atom just beyond the
  cut-off along c admits 4e8 positions, all outside the sphere.
  `searched=` in the hook counts positions examined.
- Hull: incremental triangulated hull with exact `int64_t` orientation
  tests on coordinates snapped to scale/2^18 (the bound is a static_assert
  in ConvexHull.C). With a floating-point test, a point 1e-6 off a flat face
  (CIF rounding, rotated shells with face centres) sees one triangle of the
  face but not its coplanar twin, and the surface tears. A shell whose
  slab across its least-squares plane's normal, or a hull facet's, is at
  most 2 tol thick is one face (measured from the slab's middle: the
  centroid misjudges points weighted to one side). Triangles
  are then merged while within tol of the largest seed's plane and facing
  within ~25 deg; only slivers of snapping size join by distance alone (a
  tol-size bypass swallowed thin side walls and inverted the base). A group
  whose outline is not one convex loop is cut into convex pieces (Coin
  draws faces with `SoShapeHints::CONVEX`); checking convexity per added
  triangle is wrong, as a square split through its centre is concave half
  way. `convexhull_test` checks two-manifold, Euler, outward and convex on
  puckered, rotated, rounded, near-planar and thin-prism shells.
- Transparency: while polyhedra are shown, `setBlendInsteadOfStipple(true)`
  (which loads QuickTransparency and the fallback notice as
  `setTransparencyType` does) makes the render area draw an additive request
  (orbital panels ask for DELAYED_ADD as they lose focus; faces vanish on
  white) as SCREEN_DOOR, and an unpeeled SCREEN_DOOR (software GL, no alpha,
  quick mode, slow-scene fallback) as SORTED_OBJECT_BLEND. It is applied to
  the scene script's separate capture viewer too (`p_sceneViewer`, made
  when `ECCE_VIEWER_SCENE` has no `shot` and no HOLD). No request is
  forced, so an ESP map's SORTED_OBJECT_BLEND stays. Until a panel has made
  a request the render area keeps the single-pass mode it was built with,
  so turning polyhedra off (or Reset) leaves no six-pass peeling behind.
- Thumbnails (`VizRender::thumbnail`, the Builder's on Save) disable the
  polyhedra (`setPolyhedraEnabled(false)`).
- Pitfall: the Display panel fills its controls in `refresh()`, which runs
  when it is shown; `syncPolyhedra()` at construction lets a script use them
  before that. A CIF imported by `ECCE_BUILDER_SCRIPT` has its cell hidden
  and, with bonds, a centred box: `pbc center off`, `pbc showlattice on`.
- Hooks (Builder script): `polyhedra on|off|centres ..|cutoffs ..|info`,
  `display <form>` / `display info` (the panel's report, with `polyfield`
  and `polyfieldred`), `info`, `translate X Y Z [selected]`, `select N ...`,
  `emptyclick`, `pbc center|showlattice on|off`; scene script `display
  polyhedra ...`. Tests: `apps_polyhedra_{octahedral,silicate,perovskite,
  skewed,tiny_cell,contexts,invert,nub}`, `convexhull`.
- `DisplayPanel::script` fills the style/scheme choices first if the panel
  was never shown (they were empty, and `display style X` did nothing and
  reported ok); a name not in the list is a FAIL.
