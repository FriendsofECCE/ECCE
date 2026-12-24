---
type: map
title: "Bond orders on the bonds (#576): one callback lays all numbers out at render time, and draws none on a structure that is not the table's"
area: wx-viewer
paths: [src/apps/builder/BondOrderPanel.C, src/apps/builder/BondNumbers.H, tests/bondnumbers/bondnumbers_test.C, tests/apps/bond_order_numbers_test.py]
issues: [576]
---
- One `SoCallback` in an `SoAnnotation` projects the atoms with the current GL
  matrices, so the numbers follow the camera without a sensor. `BondNumbers::place`
  drops a number that would cover an atom's middle (where labels are) or a nearer
  number. A bond needs about 58 pixels sideways (or 32 up and down); moving the number along a
  shorter one only brings it nearer an end atom. The test derives from the structure which are left out.
- Before each draw the distances of the table are compared with the structure in
  the scene. Geometry steps, animations and edits therefore never show numbers
  that belong to another geometry.
- `drawsInViewer()` is false, so opening the panel takes no viewer focus; the
  box is handed to `adoptViewerToggle()`, which gives focus on a tick, and
  closing the panel then takes the numbers away.
- The callback's data is leaked on purpose: a copy of the scene can outlive the panel.
- The colour of raster text is the one current at `glRasterPos`, not at the glyphs.
