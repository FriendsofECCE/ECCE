---
type: pitfall
title: "Saving a structure sets the state to Created, so Builder::doSave() refuses a read-only calculation"
area: wx-viewer
paths: ["src/apps/builder/Builder.C", "src/dsm/edsiimpl/ChemistryTask.C", "tests/apps/builder_save_readonly_test.py"]
issues: [1138]
---
`ChemistryTask::fragment(Fragment*)` ends by setting the state to Created: a
run calculation saved through it becomes an unrun one, silently. (A Ready one
whose atoms stay the same is made Ready again by `doSave`, #1580: see
`codereg/builder-save-keeps-ready-1580.md`.) The disabled
menu does not protect direct callers, so the check is in `doSave()`, which
returns false when nothing was saved. A new caller must act on that: closing
keeps the window open, quitting offers Save As.

A calculation can be modified and read-only at once (edited, then submitted
from the Launcher). `setDirty()` clears the flag for a read-only calculation,
so do not call it on a refused save: the edit would be lost without a question.

Fragment definitions are the one thing a finished calculation takes (#1108,
`p_fragmentsDefined`); see `codereg/counterpoise-fragments.md`.

Test: `apps_builder_save_readonly`.
