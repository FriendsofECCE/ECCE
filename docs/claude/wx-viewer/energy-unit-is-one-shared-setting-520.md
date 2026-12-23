---
type: map
title: "One energy unit setting (Display/EnergyUnit) feeds every energy plot; a relative panel under Hartree keeps its own default (#520)"
area: wx-viewer
paths: ["include/util/EnergyUnitChoice.H", "src/apps/builder/EnergyUnitPref.H", "src/apps/builder/StepPlotAxes.H"]
issues: [520]
---
`EnergyUnitChoice` (wx-free) holds the units and factors, `EnergyUnitPref`
the per-user key in `wxbuilder.ini`. Unset means each panel's own default,
so no panel changed until its user chooses. Hartree is the absolute series
(Step Plots, Geometry Trace); Scan, IRC and Reaction draw differences and
offer only kJ/mol and kcal/mol. There is no change notification: other open
panels pick the value up when they next fill. Items of a wxChoice that is
refilled need `SetMinSize(GetBestSize())` again (`EnergyUnitPref::fill`).
