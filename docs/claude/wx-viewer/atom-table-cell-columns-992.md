---
type: map
title: "Atom Table cell columns (#992): the view lists them, AtomTable drops them without a cell, GridAtomElement reads the cell through a static"
area: wx-viewer
paths: [src/wxviz/viztools/AtomTable.C, src/wxgui/wxtools/GridAtomElement.C, src/dsm/chemistry/AtomProperty.C, data/client/config/ResourceDescriptor.xml, include/tdat/CellSites.H]
issues: [992]
---
- `ap_fxcoord/fycoord/fzcoord` and `ap_occ` sit in the `xyz` view of both
  ResourceDescriptor files; `shownProperties` removes them when the fragment has
  no lattice. `fastFillTable` reuses the column set of the last `fillTable`
  (`p_withCell`, one per table: two windows can show different ones) and calls
  `fillTable` when a cell came or went.
- A TAtm does not know its fragment, so `GridAtomElement::setCell` hands the cell
  basis to the cell renderer. Anything else that builds these elements has to call
  it first, or the fractional cells stay empty.
- An atom's occupancy is 1 from its constructor on, so 0 is only ever a 0 that a
  file gave: show and write it as it is.
- The table ignores the `GeomChange` of its own edits (a refill would sort the row
  away under the user); `AtomTable::rereadRow` renews the row's other columns.
