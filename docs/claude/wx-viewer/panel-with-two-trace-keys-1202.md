---
type: pitfall
title: "A second key for a panel in PropertyPanelDescriptor.xml: the first by name is not the stored one (#1202)"
area: wx-viewer
paths: ["src/apps/builder/GeomTracePropertyPanel.C", "data/client/config/PropertyPanelDescriptor.xml", "tests/apps/trace_camera_test.py"]
issues: [1202, 475]
---
**`getPropertyNames()` gives every key the descriptor lists for the panel, in
alphabetical order, not the keys the calculation has.** With `BEADTRACE` added
next to `GEOMTRACE`, "the first PropTSVecTable key" became `BEADTRACE`, so
`isRelevant()` was false and Geometry Trace was gone, without a message, for
every calculation that has atoms. `traceKeyIn()` takes the key that is stored.
Before adding a key to a panel, look in its class for `*(getPropertyNames().begin())`
and for loops that stop at the first key of a type. `ECCE_DEBUG_PANELS=1`
prints the panels that `isRelevant()` drops.
