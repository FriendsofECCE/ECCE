---
type: pitfall
title: "`Builder::execute()` paints after every command, so a command sequence shows each intermediate state (#226)"
area: wx-viewer
paths: [src/apps/builder/Builder.C, src/wxviz/viewer/SGViewer.C, src/apps/builder/MoPanel.C, src/viz/propsgcommands/IsoSurfaceCmd.C, src/viz/propsgcommands/IsoValueCmd.C, src/inv/moiv/ChemIso.C, src/inv/wxinv/SoWxRenderArea.C, tests/apps/builder_open_drawings_test.py]
issues: [226, 343]
---
`Builder::execute(cmd)` (non-batch) ends with `SGViewer::refreshRenderArea()`,
which is `Refresh(false)` + `Update()`: a synchronous paint. A panel that
reaches its final scene through several commands therefore puts every
intermediate scene on screen, one frame each.

MoPanel's Compute ran `IsoSurfaceCmd` (built at a hard-wired 0.05, 0.002
for ESP), `SurfDisplayTypeCmd`, then `IsoValueCmd` (the slider's cutoff):
two frames of a 0.05 surface before the requested one. `IsoSurfaceCmd` now
takes an `isovalue` parameter (0 = the field-type default) and MoPanel
passes the cutoff it is about to put on the slider. Cube.C does the same
on grid selection (`tools/coin/scenes/cube-grid.scene`).

To see it headlessly: `tools/coin/scenes/calc-water-mopanel.scene`
(`mopanel <name>`, a Builder-only scene command) presses Compute and writes
every frame of the Builder canvas with the thresholds of the `ChemIso`
nodes in the scene at that frame; `ECCE_DEBUG_ISO=1` also logs each surface
`ChemIso::regenerate` actually generates.

**A longer change holds the drawings (#343).** `SGViewer::DrawHold` (nestable,
released by its destructor) turns every request meanwhile, `Refresh()`,
`requestRedraw()` and the scene's own sensor, into a note; the last release asks
for one drawing. `Builder::setContext()` and `importChemicalSystem()` hold one:
opening 1000 atoms made 23 drawings before, because Clear, Load and each display
setting run through `execute()`. A paint of the window system itself is still
drawn. Code inside a hold cannot read a new picture from the canvas, so do not
hold around playback or a `snap`. `ECCE_DEBUG_DRAW=1` prints each drawing, `=2`
who asked for it; `tests/apps/builder_open_drawings_test.py` counts them.
