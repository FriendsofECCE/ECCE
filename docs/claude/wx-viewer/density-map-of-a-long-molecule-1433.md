---
type: map
title: "The Density Map turns, widens and crops a long molecule's map at paint time; compact molecules keep the old layout (#1433)"
area: wx-viewer
paths: ["src/apps/builder/DensityMapDraw.C", "src/apps/builder/DensityMapPanel.C", "src/tdat/chemistry/DensityPlane.C", "tests/builder/densitymap_long_test.py", "tests/apps/densitymap_long_panel_test.py"]
issues: [1433, 215, 583]
---
- **Long** means a window (`window()`) at least twice as long as wide.
  `mapWindow` then widens the short side to 1/1.3 of the long one and uses a
  2 A margin, and `Map::slim` holds the short/long ratio the atoms need. The
  grid does not depend on the panel, so a resize or a PNG of another size only
  repaints; `Geometry` crops the short side to what the panel shows.
- **Turned** is a rotation, not a mirror image: u runs up, v falls from left to
  right, so the tick labels are still the plane coordinates of the CSV export.
  Do not "correct" the falling axis. All drawing goes through `Geometry::x/y`
  and all mouse positions through `Geometry::at` (`densityMapPointAt`); a
  direct `(u - u0)*scale` is wrong for a turned map.
- `Plane::upright` (set by `makeViewPlane`) forbids turning.
- A zoomed window keeps the full window's shape, so `slim` and the turn do not
  change while zooming.
- **Atom names**: the old placing (stacked when atoms project to one point) is
  kept unless names overlap or the molecule is long; then each takes a free
  place, heavy atoms first, or is left out. `dmstate`'s `labelled` line lists
  the atoms near the plane, not the names drawn.
- `densitymap_shot --layout` prints the frame, tick, legend and label
  rectangles. Tests `densitymap_long` (the drawing) and
  `apps_densitymap_long_panel` (the panel, zoomed and panned); fixture `tests/builder/long-fixtures`
  (`make_long_fixtures.py`).
