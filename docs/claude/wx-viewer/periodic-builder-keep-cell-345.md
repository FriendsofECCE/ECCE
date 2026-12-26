---
type: pitfall
title: "The Periodic Builder shows the old cell in the middle of an edit: read a choice before execute()"
area: wx-viewer
paths: [include/tdat/CrystalSystem.H, src/apps/builder/PBC.C, src/apps/builder/PBCGUI.C, tests/apps/pbc_edit_test.py]
issues: [345]
---
`PBC::execute` restores the unit cell before it runs a command, and that calls
`refresh()` with the cell from before the edit. `refresh()` drops **Keep cell**
when the shown cell does not fit it (a loaded cell is never bent), so
`unitCellChanged` keeps the choice in a local variable and sets it again.

Undo and Redo bring back a cell, not the choice: `CrystalSystem::Memory` keeps the last choice of
each cell shown, and `refresh()` asks it.

The ties are in `tdat/CrystalSystem.H` only. A chosen system goes before the
space group on an edit; Generate always follows the space group. R groups tie
nothing (two settings). The latticePanel sizer is addressed by item number
(1, 2 and 4): a new row must go into an existing item.
