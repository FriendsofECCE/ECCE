---
type: pitfall
title: "The Density Map draws its orbital in 3-D through the MOs panel, which answers back: guard the answer, and hide the surface when the map closes"
area: wx-viewer
paths: ["src/apps/builder/DensityMapPanel.C", "src/apps/builder/MoPanel.C", "src/apps/builder/VizPropertyPanel.C", "src/apps/builder/Builder.C", "tests/apps/densitymap_3d_test.py"]
issues: [1217, 1218]
---
- **`DensityMapPanel::drawIn3D` calls `MoPanel::stepTo`**, the row click's
  path (background compute, newest wins). There is no second surface code.
- **`selectMo()` tells the map (`followMo`)**, so every step would compute the
  map twice; `p_stepping` drops the answer. It must also cover
  `ensureInitialized()`: an MOs panel built by the first step selects the HOMO
  first and would move the map there.
- **The MOs panel object exists while its pane is closed** (only its widgets
  are built late) and can hold the viewer then. Nothing else would take its
  surface away, so the map does (`release3D`), when unticked or closed.
- **The map never has viz focus** (`drawsInViewer()` is false), so
  `loseFocus()` never runs for it. `closedWithoutFocus()` is called instead
  when the Builder takes it off the screen. Do not use `Show(false)` for this:
  wxAUI also hides windows for a moment while it lays out.
- An unticked **Show surface** (`staysHidden()`) is kept while stepping; only
  setting the map's own tick undoes it.
- **`setFocus(false)` also runs for every panel at Quit and on another
  calculation**, so `closedWithoutFocus()` must not give the viewer to anyone.
  Giving it back to the panel that had it (`giveBackViewer`) belongs in
  `closedByUser()`, which only the Builder's close and fold paths call.
- **`stepTo()` refuses a panel in surface mode or with localised orbitals**:
  `chooseMoFieldType()`/`canonicalRow()` would switch it and delete the surface.
- **A step shows no dialog** (`p_fromStep`): the composition's and the compute's
  progress are left out, the basis warnings go to the status line.
- `Show(false)` must stop the refine timer, and `compute()` on a closed map must
  not draw the plane (`drawPlaneInViewer` checks `IsShown()`).
- `mosurf` and other scene commands that need the MOs panel build it, and the
  first build moves the map to the HOMO: draw from the map first.
