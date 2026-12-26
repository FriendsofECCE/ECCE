---
type: pitfall
title: "A folder on a data server: one listing for all its calculations, not requests per calculation (#675)"
area: services
paths: ["src/dsm/edsiimpl/Resource.C", "src/dsm/edsiimpl/TaskJob.C", "src/dsm/edsiimpl/PropertyTask.C", "src/dsm/xml/VDoc.C", "src/dsm/dav/DavEDSI.C", "src/dsm/xml/BasicDOMParser.C", "include/dsm/EDSI.H", "src/apps/organizer/ProjectContextPanel.C", "tests/apps/organizer_server_requests_test.py"]
issues: [675]
---
Each calculation of an opened folder cost six requests: its properties, the
same with everything below it, its properties and their names again for the
VDoc, the list of `Props`, and the energy itself. On a central server each one
is a round trip.

`Resource::getChildren` now reads the folder with `EDSI::listTree` (one
PROPFIND of depth infinity) and hands each calculation its part
(`TaskJob::adoptListing`). Traps:
- Only a folder without sub-folders is read in one go (at most 500
  calculations, about 0.45 MB of memory each); otherwise one request per calculation, because the single one
  would read the sub-folders' calculations too.
- `listTree` keeps empty properties: `VDoc::propertyExists` needs their names.
- The snapshot for the VDoc is used once, within a minute, and dropped by
  `updateProps()`.
- `adoptListing` must choose the values as `DavEDSI::getMetaData(..., true)`
  does. A task class that overrides `updateProps()` must override it as well.
- `listTree` returns false for local and SSH folders and when the server
  refuses; the calculations are then asked one by one.
- Reading the answer costs more than the requests on a fast network: it lists
  every file of every calculation. `DavEDSI` parses it with
  `BasicDOMParser::parseToRead`, which does not copy the document. Not for a
  document that is written again: it keeps the encoding of its text.
- Walk a property list with `getNextSibling()`; `DOMNodeList::item(i)` counts
  from the first node each time.
- The energy is still one GET for each calculation, so the table does not wait
  for it: `ProjectContextPanel::energyTick` reads them after the table is
  shown, 50 ms at a time. A read can wait for a login and the table be rebuilt
  meanwhile (`p_tableBuilds`); it does nothing while an event loop yields.
- Energies in memory are filled in at once, so a refresh neither asks again
  nor blinks. Code that reads the column as a whole calls `readEnergies(-1)`.
- `ECCE_TEST_ORGANIZER_TIMING` prints the requests sent before the table shows.
