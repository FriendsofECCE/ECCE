---
type: map
title: "The Density Map's grid has finer cells where a contour line would be ragged; Map::z alone is not all of the field (#532)"
area: wx-viewer
paths: ["src/tdat/chemistry/DensityPlane.C", "include/tdat/DensityPlane.H", "src/apps/builder/DensityMapDraw.C", "tests/tdat/densityplane_test.C"]
issues: [532, 215]
---
- `Evaluator::map` fills `Map::z` as always and then `refineMap` adds
  `Map::fine`: single grid cells sampled 2 to 8 times finer, chosen from the
  second differences of the grid (no new evaluation) where a line crosses. The
  cell that holds a nucleus in the plane is always cut 8 times.
- Read a value with `Map::at(u, v)` and lines with `contour()`; both use the
  fine cells. `z[j*nu + i]` is the grid only, as in the CSV export.
- `zmin`/`zmax` include the fine points, so the peak at a nucleus no longer
  depends on where the grid falls. A new quantity with narrow peaks needs its
  levels in `mapLevels`, or no cell is refined.
- `map(..., refine = false)` gives the plain grid: the panel uses it for the
  coarse map while zooming or stepping, `densitymap_shot --plain` for
  comparison.
