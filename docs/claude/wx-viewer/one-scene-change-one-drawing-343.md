---
type: pitfall
title: Drawing the scene asked for the scene to be drawn again
area: wx-viewer
paths: [src/inv/wxinv/SoWxRenderArea.C, src/inv/wxinv/SoWxViewer.C, src/apps/builder/Builder.C]
issues: [343, 570]
---
`SoWxViewer::actualRedraw()` sets the camera planes and the headlight before
it renders. Coin reports a field set to its own value as a change, so each
drawing scheduled another one of the same scene. With 10 000 atoms one
drawing takes seconds without a graphics card, and the window does not answer.

`SoWxRenderArea::noteDrawnScene()` remembers which scene is on the canvas (node
id and background) and `renderCB()` skips a request for that same scene.

What this asks of new code: a change outside the scene graph (transparency,
antialiasing, something drawn by hand) must call `requestRedraw()` or
`Refresh()` on the canvas. `getSceneManager()->scheduleRedraw()` alone is
skipped when the scene is unchanged.

`ECCE_DEBUG_DRAW=1` prints one line per drawing with its time and one per
skipped request.
