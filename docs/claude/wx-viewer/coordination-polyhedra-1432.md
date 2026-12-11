---
type: map
title: "Coordination polyhedra (#1432): CoordPolyhedra is rebuilt with the cell images; periodic centres use the cut-off, never bonds; Display panel controls must be synced before a script uses them"
area: wx-viewer
paths: [src/viz/nodes/CoordPolyhedra.C, src/apps/builder/PBC.C, include/viz/CoordPolyhedra.H, src/util/chemutil/ConvexHull.C, include/util/ConvexHull.H, src/viz/sgcommands/SGContainer.C, src/apps/builder/DisplayPanel.C, src/apps/builder/SurfaceStyle.C, src/apps/builder/BuilderScript.C, tests/apps/polyhedra_test.py, tests/util/convexhull_test.C]
issues: [1432]
---
`CoordPolyhedra` owns the `polyhedra` separator under `SGContainer`'s main
separator (after the structure). `SGContainer::updateCellImages` calls
`updatePolyhedra` first, so every path that already refreshes the cell images
(`touchChemDisplay`, `touchLattice`: edits, trace and normal-mode steps,
style changes) moves the polyhedra too. A new path that moves atoms without
`touchChemDisplay` leaves both stale. The selection is not such a path:
`Builder::eventMCB` rebuilds on `SelectionChanged` when a centre is
`selection`.

- Settings are process-wide (`CoordPolyhedra::setSettings`), stored by
  `SurfaceStyle` in `wxbuilder.ini` as `Display/Polyhedra*`, like the cell
  colour. Another tab picks a change up at its next rebuild.
- Ligands: bonded atoms for a molecule; the per-element cut-off for a centre
  without bonds and for every centre of a periodic structure, because ECCE
  bonds do not cross a cell face (a corner Ti has at most three bonded O).
  The search wraps each difference vector to the nearest image and then
  tries `floor(cut/height + 1/2)` further cells per axis, with the
  replicated block as the repeat unit.
- Boundary copies follow the cell-image rule (fractional 0 or 1 within
  1e-3 of the box corner). They are built into `imagesRoot()`, which sits
  under `latticeswitch` beside the cell images: `PBC::showLattice(false)`
  rebuilds nothing, so copies kept in the main separator stayed on screen
  after the cell was hidden.
- Pitfall for tests: a CIF imported by `ECCE_BUILDER_SCRIPT` has its cell
  hidden, and a CIF that gets bonds (SrTiO3 does) has a centred box, so no
  atom is on a face: `pbc center off` and `pbc showlattice on` first.
- Pitfall for screenshots: under Xvfb (llvmpipe) depth peeling takes over
  100 ms a frame and falls back to the screen door, which draws the faces
  as a stipple; `ECCE_TRANSPARENCY_FALLBACK_MS=0 ECCE_GL_PATH=hardware`
  keeps the blend.
- The hull is brute force over triples with a 0.02 A plane tolerance;
  coplanar facets merge into one polygon (a cube has 6 faces, not 12).
- Pitfall: the Display panel fills its controls in `refresh()`, which runs
  when it is shown. A script reaching `DisplayPanel::script` before that read
  empty fields and stored them; `syncPolyhedra()` at construction fixes this
  for the polyhedra controls. Any new control that `applyX()` reads back
  needs the same.
- Faces are drawn with material transparency 0.5 and two-sided lighting;
  switching them on requests SCREEN_DOOR, which a Coin build on hardware GL
  turns into depth peeling (see coin-sorted-layers-blend-is-the-default-lobe-transparency.md);
  on the software path it is a stipple.
- Hooks: Builder script `polyhedra on|off|centres ..|cutoffs ..|info`,
  `info` (count line), `translate X Y Z [selected]`; scene `display
  polyhedra ...`; `pbc center|showlattice on|off`. Tests: `apps_polyhedra_{octahedral,silicate,perovskite}`,
  `convexhull`.
