---
type: pitfall
title: "A Resource* kept past the event dangles: the pool deletes the object when a calculation is removed or replaced"
area: wx-viewer
paths: [src/apps/organizer/ProjectContextPanel.C, src/wxgui/wxtools/GridPropElement.C, src/dsm/edsiimpl/Resource.C, src/dsm/edsiimpl/EDSIFactory.C, tests/apps/organizer_table_removed_test.py]
issues: []
---
`EDSIFactory::removePoolResource()` deletes the `Resource` of a removed
calculation and everything below it, at once. It runs for Delete, for a
replaced example (`StoredCalcCopy`) and for the message that another program
or user deleted something (`CalcMgr::updateRemoveNode`), and always before the
project table is filled again. `ProjectContextPanel::refresh()` reads the old
rows first, for the cursor and the selection.

- `GridPropElement::getResource()` returns 0 for such a row
  (`Resource::life()`, no request to the server): test it before use.
- A renamed or moved calculation keeps its object; only its URL changes.
- Not covered: tree items (`WxResourceTreeItemData`) hold a plain pointer.
  Delete the items before the resource goes, as `openExampleSet` does.
- To see such a fault every time, start the program with
  `MALLOC_PERTURB_=165`; without it the freed text often still reads well.
