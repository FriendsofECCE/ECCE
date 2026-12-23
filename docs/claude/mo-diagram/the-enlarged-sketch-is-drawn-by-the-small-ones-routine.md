---
type: map
title: The enlarged phase sketch is drawn by the small sketch's routine
area: mo-diagram
paths: [src/apps/builder/MoDiagramCanvas.H, src/apps/builder/MoDiagramPanel.C]
issues: [370]
---
A click on a small sketch copies its level and the column's sketch fields
(`p_sketchHits`, refilled on every paint) and draws them again through
`drawSketch` with a `SketchView` (scale, yaw, enlarged = two colours and atom
labels). Do not write a second drawing routine: the two would drift.
The overlay is drawn in `onPaint` only, never in `paintOnto`, so exports and
`hitsText` do not contain it. The 40 ms timer runs only while the sketch is
open, oblique, not held, not hovered and the canvas is shown. Script:
`modiagram <name> zoom|zoomangle|zoompng|zoomstate`.
