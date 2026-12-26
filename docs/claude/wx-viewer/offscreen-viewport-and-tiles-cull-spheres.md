---
type: pitfall
title: "Saved images: an offscreen render's window is 100 x 100, and Coin draws large ones in tiles; culling must allow for both"
area: wx-viewer
paths: [src/inv/moiv/ChemDisplay.C, src/inv/moiv/ChemDisplaySpheres.C, src/inv/moiv/ChemDisplaySpheresLOD.C, src/inv/moiv/ChemOctreeNode.C, src/wxviz/viewer/VizRender.C]
issues: [1059]
---
`VizRender::image` renders at twice the wanted size (once above 8192 pixels), and Coin splits a render that is larger than the GL limit into tiles, each a GLRender of its own with its own view volume.

- **Size of the view: `getViewportSizePixels()`, never `getWindowSize()`.** In a render that is not tiled the viewport region reports a window of 100 x 100. `ChemDisplay` drops spheres that cover less than one pixel, so it dropped every sphere narrower than about 1 % of the picture. Tiled renders reported the tile, so the same picture at 4x was right and hid the fault.
- **The octree files items by a point.** A node whose box lies just outside the view volume used to be skipped with the parts of its spheres that reach in: a cut sphere at a tile border (and at the window's edge). `getIndexes` takes `drawnReach()`, the largest sphere radius, or half the longest bond plus its radius, or 4 Angstrom with residues. A new item drawn further from its point must be added there.
- A node wholly inside is accepted as before, so a scene that fits the window costs the same; only the nodes along the edge are added.
- Force tiles in a test with `COIN_OFFSCREENRENDERER_TILEWIDTH` and `..._TILEHEIGHT`: `tests/apps/image_tiles_test.py`.
- **Near and far planes are set by a paint.** A picture made after a turn that no paint has followed (scripts: `rotate`, `saveimage`) must fit them first, `SGViewer::fitClippingPlanes()`, or the old near plane cuts the nearest atoms open.

Not handled: a label whose anchor is outside the tile is not drawn in it (`pointInScreen`, and GL itself drops a `glRasterPos` outside the view), so a label can be cut at a border. A sphere whose square covers a whole tile is skipped (`n == viewsize`).
