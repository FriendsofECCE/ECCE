---
type: map
title: "Cloud of dots: the fourth child of the isosurface switch, filled only when chosen; an empty dot set must have no SoCoordinate3 (#786)"
area: wx-viewer
paths: [src/viz/propsgcommands/DotCloudNode.C, include/viz/DotCloudNode.H, src/tdat/chemistry/DotCloud.C, src/viz/propsgcommands/SurfDisplayTypeCmd.C, src/apps/builder/SurfaceStyle.C, src/apps/builder/MoPanel.H]
issues: [786, 881]
---
`IsoSurfaceCmd` hangs an empty cloud after solid, mesh and contour;
`SurfDisplayTypeCmd` draws the dots (`DotCloud::sample`, wx-free) when the
type is "Cloud of dots" and `IsoValueCmd` only recolours it. Grids that are no
probability (ELF, LOL, NCI, any colour field) get no cloud child, and the
command then shows the solid surface.

- A default `SoCoordinate3` holds one point at the origin, so an empty point
  set under one draws or widens the view box there. Leave both nodes out.
- `MoPanel::MenuIds` are written to `wxbuilder.ini` as numbers
  (`MO/Surface`, `MO/Colors`, `MO/Transparency`; `SurfaceStyle` even compares
  with "9789"). New entries go last in the enum; `surfaceId()` maps the type.
- A new orbital-like field type must be added to `orbital` in
  `DotCloudNode::fill`, or its |psi| is sampled instead of |psi|^2.
- Sampling is per cell with the interpolated field, not per grid point with
  jitter: jitter puts dots half a grid step across a nodal plane.
