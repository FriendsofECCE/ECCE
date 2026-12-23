---
type: map
title: "Show Water hides in SGContainer, not in the atoms' display style: ask isHiddenWater() too (#1201)"
area: wx-viewer
paths: ["src/viz/sgcommands/SGContainer.C", "src/tdat/chemistry/LigandSelect.C", "src/wxviz/viewer/PovrayCmd.C", "src/viz/sgcommands/HydrogenBondsCmd.C"]
issues: [1201]
---
- `touchChemDisplay()` leaves out the atoms of `findHiddenWater()`. Their
  `displayStyle().isDisplayed()` stays true, so code that draws or exports
  atoms by itself must also ask `SGContainer::isHiddenWater(i)`.
- `removeUnusedStyles()` keeps the style of hidden water: an atom whose style
  has no display is dropped without a message when it is shown again.
- `WATER_AUTO` is worked out from the structure at each touch (beads, more than
  half water, not all), so thumbnails and trace frames follow without a hook.
  A Martini bilayer with 10 W per 12-bead lipid is below half and stays shown.
