---
type: pitfall
title: "The MO diagram export draws the calculation column the window shows"
area: mo-diagram
paths: ["src/apps/builder/MoDiagramCanvas.H", "src/apps/builder/MoDiagramPanel.C", "tests/apps/modiagram_panel_test.py"]
issues: [1600]
---
`exportModel` used to set `p_modelOnly`, which also skipped `layoutCalc`/`drawCalc`,
so PNG and SVG lacked the calculation column (energies, "overlap 0.95") and its
header, with or without "pi system only". `p_modelOnly` now only drops the hint and
description lines; anything new that the window draws must not be gated on it.
