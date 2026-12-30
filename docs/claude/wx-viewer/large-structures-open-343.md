---
type: pitfall
title: "What made a large structure slow to open: per-row grid attributes, measuring every cell, and drawings nobody asked for"
area: wx-viewer
paths: [src/wxgui/wxtools/GridModel.C, src/apps/builder/UnitCellPanel.C, tests/apps/builder_large_open_stalls_test.py, src/wxgui/wxtools/WxGridView.C, src/wxgui/ewxClasses/ewxGrid.C, src/inv/wxinv/SoWxRenderArea.C, src/wxviz/viewer/SGViewer.C, src/apps/builder/Builder.C]
issues: [343, 570]
---
Tables. `wxGrid::SetRowAttr()` searches a list of all rows that have an
attribute, so one per row is quadratic; `AutoSizeColumns()` lays out the text
of every cell. From 1000 rows on `WxGridView` colours rows with a
`wxGridCellAttrProvider` and `ewxGrid::autoSizeColumnsOfLongTable()` measures
each text once, digits taken as equal. Shorter tables keep the attributes:
`GridDropTarget` changes a row's own attribute in place.

Drawings. Coin reports a field set to its own value as a change, and each
drawing sets the headlight, so a drawing asked for the same picture again.
`renderCB()` skips a request for the scene that is on the canvas
(`sceneIsDrawn()`: root node id and background). A change outside the scene
graph (transparency, something drawn by hand) must therefore call
`requestRedraw()` or `Refresh()` on the canvas;
`getSceneManager()->scheduleRedraw()` alone is skipped.
`SGViewer::processEvent()` draws only when the event changed the scene, and
`Builder::quit()` stops the canvas before it winds the panels down.

There is no progress bar on purpose: nothing during an open yields, so a
second Open, a delete or a close waits until the structure is complete
(`openbusy` in `tests/apps/builder_large_open_test.py`). What remains is
single drawings, which no progress bar could divide.

`ECCE_DEBUG_DRAW=1` prints one line per drawing with its time.

Pauses (`apps_builder_large_open_stalls`, `ECCE_STALL_LOG`, 50,001 atoms):
`GridModel::sortGrid()` skips a table already in order (each comparison
parses two strings); `Builder::atomsOutsideView()` takes one view matrix,
not one `projectToScreen()` per atom; `UnitCellPanel::hasCell(calc, frag)`
answers from the Builder's structure, so neither the menu nor
`isRelevant()` reads the file again. Anything asking a calculation for
its fragment during an open re-reads the whole file.
