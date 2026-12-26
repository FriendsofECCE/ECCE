---
type: map
title: "One energy unit setting (Display/EnergyUnit) feeds every energy plot; a change redraws all followers (#520)"
area: wx-viewer
paths: ["include/util/EnergyUnitChoice.H", "include/wxgui/EnergyUnitPref.H", "src/apps/builder/StepPlotAxes.H", "src/tdat/reaction/EnergyFormat.C"]
issues: [520]
---
`EnergyUnitChoice` (wx-free) holds the units and the only factors the windows
use; `EnergyFormat` takes them from there. `EnergyUnitPref` holds the per-user
key in `wxbuilder.ini` (unset: kJ/mol) and the list of followers: a panel calls
`fill(choice)` and `follow(this, redraw)`, its own handler only calls `set()`,
and `set()` runs every redraw, the caller's included. Drawing in the handler
as well draws twice. The list is per process: with `ECCE_ONE_PROCESS=0` other
programs see the change when they next start.
A script command passes its unit through `EnergyUnitChoice::fromWord`, never
through the setting, so its output does not depend on the user.
A panel keeps the values in the unit they come in and converts when it shows
them (`textFromKJ`, `decimalsFor`), so a change needs no new run of a program;
an exported table goes through `csvFromKJ`, which renames `*_kJ_mol` columns.
Items of a wxChoice that is refilled need `SetMinSize(GetBestSize())` again.
