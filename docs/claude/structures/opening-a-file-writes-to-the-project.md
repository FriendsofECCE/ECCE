---
type: pitfall
title: "A picker that needs a name and a thumbnail writes to the project before the user agrees to anything"
area: structures
paths: ["src/apps/organizer/DockSetupDialog.C", "src/apps/organizer/CalcMgr.C"]
issues: [1416]
---
**`DockSetupDialog::openFile` stores the file into the project the moment it
is opened, long before Create.** It has to: a structure outside the project
has no name and no thumbnail, and the pickers show both. The cost is that
every structure the student merely *looked at* is in the project, so a dialog
that is then cancelled has still changed it — one structure per attempt, plus
`name-2`, `name-3` for a file opened more than once.

Anything that stores to show something must therefore say what happens to it
when the user backs out. Here Cancel removes them again (`discardStored()`),
which is only safe because of two facts worth re-checking before copying the
pattern: the dialog is modal, and a calculation is made only on Create, so
nothing can refer to them yet.

Two details that are easy to get wrong:

- Reuse of an already-opened file must be keyed on the file *as it was read* —
  path, size and modification time — not on the path alone, or a file the
  student fixes and opens again silently gives the old structure.
- It must also be keyed on the answer to the protein-and-ligand question. The
  same PDB opened twice and split differently is two different outcomes, so
  keying on the file alone would quietly refuse the second one.

A structure that will not delete must stay reported (`storedAnything()`), or
the tree is refreshed into claiming the project is empty of something that is
still in it.
