---
type: map
title: "Ray-traced images: atoms and bonds from the ChemDisplay elements, everything else from SoCallbackAction primitives; labels as a 2-D overlay"
area: wx-viewer
paths: [src/inv/moiv/ChemDisplayCylinders.C, src/util/genutil/RayTracer.C, include/util/RayTracer.H, src/wxviz/viewer/RayTraceScene.C, include/wxviz/RayTraceScene.H, src/apps/builder/Builder.C, src/apps/builder/BuilderScript.C, src/apps/builder/RayTraceOptionsDialog.C, tests/raytrace/raytrace_unit.C, tests/apps/raytrace_test.py]
issues: []
---
File > Ray-traced Image (PNG)... and the Builder-script command `raytrace`
draw with our own renderer (`RayTracer.C`, no wx, no Coin; one BVH over
spheres, cylinders and triangles). `RayTraceScene::collect` runs one
`SoCallbackAction` over `SGViewer::getTopNode()`:

- A `ChemDisplay` pre-callback reads the `ChemBaseData`, `ChemDisplayParam`,
  `ChemRadii` and `ChemColor` elements and the node's `atomIndex`/`bondIndex`
  ranges, rebuilds spheres and cylinders with ChemDisplay's own rules (radius
  scale, ball-and-stick factor, bonds trimmed 5 % inside the spheres, half
  colours meeting in the middle of the visible part, round joints for stick
  and wireframe), and returns PRUNE so its tessellated primitives never come.
  A new display rule in ChemDisplay must be repeated there.
- `SoSphere` (cell images) becomes an exact sphere; `SoText2` and ChemDisplay
  atom labels become a 2-D overlay drawn with wxMemoryDC after rendering.
- Multiple bonds come from `ChemDisplay::getBondPieces` (the same
  `multiBondParts`/wireframe rules as GL, from `bondAttributes` of the last GL
  render), so they show only where the view shows them (bond orders appear
  only with View > Advanced > Show Bond Orders Used by Clean).
- `SoShapeHints` SOLID with a known vertex order: triangles are back-face
  culled as GL does, else transparent lobes stack their insides into rings.
  Isosurface lobe colours are read from the shape's own SoVertexProperty
  orderedRGBA.
- Every other shape arrives as triangles (material per vertex index, so
  packed ESP colours work) or line segments (cylinders in their plain colour,
  width from the canvas: `pixel` = view height at the focal distance over the
  canvas height). `SoDrawStyle::LINES` surfaces become edge lines.
- Camera: Coin's `SoCallbackAction` with the picture's viewport gives the view
  volume the camera sets for that aspect (ADJUST_CAMERA); rays go through
  `projectPointToLine` corners, so perspective, orthographic and zoom match.

Not drawn: bond labels and residue styles (`notes` says so), the selection
highlight. `render` runs on worker threads; `RayTraceScene::image` watches
from the main thread (wxProgressDialog after 0.5 s, Cancel), never touching wx
from a worker. Random numbers come from the pixel, so the
picture does not depend on the thread count (the unit test compares 1 and 3).
A picture larger than the view goes through `MoPanel::renderOnFineGrid` like
Save Image.
Transparent primitives (alpha < 0.99) cast no shadow and occlude no ambient
light (`Tracer::opaqueHit`): a lobe shadowing the lobe behind it drew a faint
extra circle and darkened the inner lobe, which the viewer never shows.

A test that compares a ray-traced picture with the viewer's pixel by pixel
(atom positions, runs across a bond) must ask for `1x plain nofit`: the default
is twice the view's size, the glossy look (POV-Ray's finishes, white
highlights) and the camera window fitted to the structure (`fitCamera`), which
moves every atom away from where the viewer draws it.

The glossy look copies POV-Ray on ECCE's own .pov export (PovrayCmd:
`SGFinish` plastic for atoms and bonds, `Glassy` for isosurfaces, the light at
the camera moved back by the viewer light's direction).  POV-Ray clips each
sample before anti-aliasing; without that, white hydrogens (ambient 0.4 +
diffuse 0.8 = 1.2) bleed into their edges.  Glassy's reflection 0.2 is left
out: POV-Ray's own pictures of the lobes show no trace of it.
