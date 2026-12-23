---
type: map
title: "Close levels: the labels move, the levels do not, and no name goes without a sign"
area: mo-diagram
paths: [src/apps/builder/MoLabelRows.H, src/apps/builder/MoDiagramCanvas.H, tests/look/modiagramlabels.py, tests/look/modiagramlabels.C]
issues: [542]
---
`MoDiagramCanvas::labelRows()` gives labels their lines; `openRows()` alone
decides where levels are. Every column of the model diagram uses it: the
computed column directly, both sides of the model's bars through
`placeLabels()`, a fragment column through `drawOuterLabels()` when its rows
are closer than a line of text.

- Order of giving way: one line each in a smaller font, then shared lines, then
  "+N". A construction label too wide for its room becomes "σ*(…)". Dropping it
  altogether for lack of width (the old `constructMode` 2) left no sign, and it
  is the label that says how the orbital is made.
- Width for the model column comes from shorter correlation lines, then from
  moving the right fragment column out as far as its own labels allow.
- The right column's names must end at `p_labelLimit`. `drawLabel()` steps
  aside instead, which printed Cr(CO)6's ligand names over the computed column.
- The white boxes behind the labels are painted before any text: the box of the
  next line otherwise cuts the subscripts of the line above.

`modiagramlabels.py` paints the real canvas from the stored dumps at five
sizes. It needs only the libraries of a build, not the new builder:
`--canvas-dir DIR` paints with another version of the header, for a
before/after count. The dumps in `tests/modiagram/expected` hold no pixels and
cannot see any of this. Many diagrams have no construction labels at all
(`construct=-`, the fragment-orbital construction), HCN among them.
