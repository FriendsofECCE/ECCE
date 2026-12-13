---
type: pitfall
title: "Label colours live in every ChemColor node; a style with its own colour scheme has its own (#1357)"
area: wx-viewer
paths: [src/viz/sgcommands/SGContainer.C, src/viz/sgcommands/ForegroundCmd.C]
issues: [1293, 1357]
---
Atom, bond and residue labels are drawn from the current ChemColor, and a style whose colour scheme is not "Element" (Cartoon, ribbons) has its own ChemColor that replaces the shared one while it draws. Its label colours default to white, so setting only the shared node (#1293) left Cartoon labels white on white. `SGContainer::setLabelColor` sets all of them and `createStyle` paints a new style's node with the current foreground; never set a label colour on `getColorNode()` directly. `tests/apps/residue_label_colour_test.py` renders the check.
