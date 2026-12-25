---
type: map
title: "Trajectory playback: what a frame costs in software GL, and the fewer-facets batch used while playing (#570)"
area: wx-viewer
paths: [src/inv/moiv/ChemDisplayMoving.C, src/inv/moiv/ChemOctreeNode.C, src/inv/moiv/ChemUnitSphere.C, src/inv/moiv/ChemDisplaySpheres.C, src/inv/moiv/ChemDisplayCylinders.C]
issues: [570, 420]
---
- Nearly all of a sphere or cylinder frame is triangles: `atomSphereComplexity` 0.7 gives 990 vertices
  per atom at 2000-4000 atoms, whatever its size on screen. Wireframe was mostly the octree.
- `ChemOctreeNode` decides leaf/children when a view first needs the node. The lists and
  their order are the same as with a tree built in full, so pictures are too.
- `ChemUnitSphere` sends its strips directly. A GL display list of them (tried in 9.7) made atoms with
  a style of their own vanish and a changed Sphere Quality show the old picture; do not bring it
  back without `atom_opacity_test.py` and `display_style_test.py`.
- `ChemDisplay::setMoving(true)`: above 1000 atoms, opaque, unselected spheres and half-coloured
  round-capped bonds are one indexed batch each, facets within half a pixel of round. The caller
  must switch it off and redraw. Selected atoms still take the full path.
- Offscreen benches on a machine with an NVIDIA card use that card through EGL even with
  `LIBGL_ALWAYS_SOFTWARE=1`; set `__EGL_VENDOR_LIBRARY_FILENAMES` to Mesa's 50_mesa.json.
- Turning by hand uses it too (#420). Hook the camera steps (`handMoved()` in `SGViewer.C`), not the
  interactive start/finish callbacks: only the left button raises those, not the right button or the wheel.
  Hand and players share one rest timer.
