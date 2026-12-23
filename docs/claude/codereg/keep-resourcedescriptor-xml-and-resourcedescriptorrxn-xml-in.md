---
type: checklist
title: "Keep `ResourceDescriptor.xml` and `ResourceDescriptorRxn.xml` in step"
area: codereg
section: "New-code checklist (gotchas found integrating ORCA, issue #38)"
paths: ["data/client/config/ResourceDescriptor.xml", "data/client/config/ResourceDescriptorRxn.xml", "src/dsm/xml/ResourceDescriptor.C", "src/dsm/xml/CodeFactory.C", "src/apps/organizer/SessionContextPanel.C", "src/apps/organizer/CalcMgr.C"]
issues: [38]
---
Only for types still in these two files. A new code is in neither: its block is
`resource.xml` in its pack (`docs/adding-a-code.md`).

**Keep `ResourceDescriptor.xml` and `ResourceDescriptorRxn.xml` in
step.** Each needs the new code's full `<ResourceType>` block *and* a
`<ContainsResource name="..._es"/>` entry on `project`; missing either
makes the "New Calculation" menu (and, in the Rxn file, the CalcEd
code-switch toolbar) silently omit the code. Only the Rxn file is read
since #873: `ResourceDescriptor.C` used to pick it only when
`bin/dirdyed` existed, and that editor is gone, so the Rxn file is the
live one and `ResourceDescriptor.xml` is a stale twin (kept in step by
`tests/dialogs/resources.py` until it is deleted). Edit the Rxn file
first.

Why the `.edml` alone is not enough: `CodeFactory::getFullySupportedCodes()`
(CalcEd's code-switch *buttons*) discovers `.edml` files by directory
scan, but the "New..." *menu* (`CalcMgr::getContextMenu`/
`SessionContextPanel.C`) reads the clicked node's own
`ResourceType::getContains()` from these files.
