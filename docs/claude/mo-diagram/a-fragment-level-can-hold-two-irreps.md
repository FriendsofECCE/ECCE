---
type: pitfall
title: "A fragment level can hold two irreps: its label names every one (#1582)"
area: mo-diagram
paths: [src/tdat/chemistry/ModelDiagram.C, src/apps/builder/MoDiagramCanvas.H, tests/apps/modiagram_merged_label_test.py, tests/ecceqm/fixtures/sf6, tests/apps/modiagram_one_orbital_label_test.py]
issues: [1582, 1584, 1607]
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
- After a bond pick (#1584) the model levels keep the parent group's
  degeneracy: Cr(CO)₆ picked at Cr–C is labelled in C₄ᵥ, but its t₂g level
  (three orbitals) is matched to a calculated "e" and its e_g level (two) to
  "a1". A single FO voting through such a level was named e. When the labels
  have degenerate irreps, only levels whose irrep dimension equals their
  degeneracy vote, and no irrep larger than the set can name it; abelian
  labels (a code's D2) keep the old vote.
- The centre column (#1607): such a level is named by every calculated level
  it covers, matched one first ("9e + 2b2"); if no set of levels adds up to
  its degeneracy it gets no label. Check: the centre part of
  `tests/apps/modiagram_one_orbital_label_test.py`.
