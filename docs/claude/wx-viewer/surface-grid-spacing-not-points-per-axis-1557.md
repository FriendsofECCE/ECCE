---
type: pitfall
title: "MOs panel surface grids: a spacing in Angstrom, not 30 points per axis (faceted small-molecule surfaces)"
area: wx-viewer
paths: ["src/apps/builder/MoPanel.C", "src/inv/moiv/IsoLib.C", "src/viz/propsgcommands/IsoSurfaceCmd.C", "tests/apps/surface_smooth_test.py", "tests/apps/saveimage_test.py"]
issues: [1557]
---
`MoPanel::requestedGrid` used the Define Grid dialog's 30 points per axis over
the molecule + 4 A padding (+ face-check growth), so the spacing came from the
box: 0.37 A for Li2, coarser for a grown box. A Li2 core density at 0.05 au is
~1 A across, three cells: drawn as a polyhedron with dark edges where the
smooth gradient normals disagree with the big facets. Normals were already
from the field gradient (IsoLib `gradient()`, central differences); the grid
was the cause.

Now: spacing 0.1 A, widened in 2 % steps until the total is under 2e6 points;
the dialog's numbers are a minimum. Save Image divides the spacing by its
factor (cap 160^3) and logs `MOPANEL: fine grid NXxNYxNZ (screen ...)`.
`gridfaces` writes `dim` and `ms`; `surface_smooth_test.py` judges spacing,
longest facet edge and area fractions of rough / flipped facets from
`exportiso`, and prints compute times for benzene and a 57-atom complex.

The MO starting isovalue was 25 % of max|psi| on the grid, so the spacing
moved it (O2 MO 5: 0.104 at 30 points, 0.143 at 0.1 A): a finer grid comes
closer to the peak. It is now the |psi| whose surface encloses 90 % of the
grid's integral of psi^2 (`enclosingIsovalue`, a psi^2-weighted histogram
over log10|psi|), which hardly depends on the spacing. `mogridspacing <A>`
and `gridfaces`' `enclosed`/`norm` lines let the test compare 0.1 and 0.2 A.
The Isovalue box's drop-down holds the slider (SliderCombo, shared with
other panels), so the presets are a separate "Start at" list on the
"Ignore |coef| <" row (a row of its own cost the MO table its eighth row at
1366x768, `apps_panel_layouts`), shown only for MO and Localised MO: "90 % of the orbital" or "0.05 au"
(`p_isoPresetIndex`, scene command `mopreset 90|0.05`).
The per-atom walk (localised orbitals, no results.h5, ECCE_SURFACE_PROPS=1;
`MoPanel::computesByWalk` mirrors ComputeMoCmd's condition) took 37 s for
benzene at 2e6 points and timed out the surface tests: it is capped at 3e5.
