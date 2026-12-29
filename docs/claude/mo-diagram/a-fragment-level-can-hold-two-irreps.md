---
type: pitfall
title: "A fragment level can hold two irreps: its label names every one (#1582)"
area: mo-diagram
paths: [src/tdat/chemistry/ModelDiagram.C, src/apps/builder/MoDiagramCanvas.H, tests/apps/modiagram_merged_label_test.py, tests/ecceqm/fixtures/sf6]
issues: [1582]
---
`FragmentOrbitals::groupFos()` makes one set of every FO of a fragment
within `DEGENERATE_EH` (1e-4 Eh), whatever their symmetry. In the
model-first diagram the six F of SF₆ (picked at S) give e_g and t1u F 2p
combinations at one EHT energy: one level of five orbitals.

`ModelDiagram::build()` named a set by the irrep of the model levels holding
most of its weight ("Sets of the right side get the irrep..."): t1u at 3/5
won, and the level read "t1u" with five lines and five electrons, the e_g
pair (joined to 3e_g nb) invisible in the label.

- `SetD::irrepName` lists every irrep with at least half an orbital of the
  set's weight (the weights are orbital counts: share x degeneracy summed over
  model levels), in the map's order, "eg + t1u". `SetD::irrep` stays the
  plurality irrep; the label, the hover "Made of:" names use `irrepName`.
- `MoDiagramCanvas::splitLabel()` sets each name of an "a + b" label on its
  own, or the second irrep is drawn flat (t1u without subscript).
- The sets are not drawn apart: FOs of an accidentally degenerate group are
  mixtures, so a split by irrep would have to rotate them first.
- Check: `tests/apps/modiagram_merged_label_test.py` asserts, for every
  fragment level, that the irrep dimensions a label names add up to the
  level's degeneracy.
