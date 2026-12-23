---
type: pitfall
title: "Geometry constraints are edited in the Builder and stored with the calculation; the input uses them only for Geometry/GeoVib"
area: codereg
section: "Input writers"
paths: ["include/tdat/GeomConstraintUse.H", "src/apps/builder/GeomConstraintsPanel.C", "src/apps/builder/Builder.C", "src/apps/calced/CalcEd.C", "src/apps/calced/ESInputController.C", "src/tdat/chemistry/GeomConstraintModel.C", "src/tdat/chemistry/GeomConstraintPick.C", "tests/apps/builder_constraints_test.py", "tests/apps/calced_constraints_line_test.py", "scripts/parsers/ai.ecceqm"]
issues: [306, 456, 461, 1483]
---
The constraint model (`GeomConstraintModel`) holds `TAtm*`, so it follows the atoms
of one fragment and must be rebuilt when that fragment object is replaced. The Builder
keeps one per open context (`Builder::constraintModel`), loads it from the calculation
when the context opens, drops atoms that no longer exist (`cleanUnmatchedAtoms`) and
writes it back only in `doSave` (`saveConstraints`). The Calculation Editor has no
model: it counts the stored constraints for its note and opens the Builder.

Undo and redo (`FragCloneCmd::restoreFrag`) replace the fragment and free its atoms: get the model only
through `constraintModel()`, which makes the constraints again from the atom numbers in
`p_constraintHistory`. The new fragment usually gets the freed one's address, so compare `Fragment::atomsSerial()`
(`GeomConstraintModel::follows`), never the pointer. `constraintsFollowStructure()` runs on every `GeomChange`, panel
open or not (#381); it is the only place that may drop constraints for the structure. A delete publishes
`SelectionChanged` before `GeomChange`: the panel's refresh calls it too instead of `cleanUnmatchedAtoms()`.

Two traps found on the way:
- `CalcEd::subjectMCB` (run when the Builder saves) used to call `clearGeomModel()`,
  which *deleted the stored file* and rebuilt from nothing. Nothing in the editor may
  write the geometry constraint model any more.
- `GeomConstraint::operator==` compares the atom *sets*, so `H2-N1-H3` and `H2-H3-N1`
  are "duplicates". The order is kept as picked; `orderConstraintAtoms` puts an angle's
  bonded centre in the middle before the constraint is made.

**Which run types and kinds** is the code's `.edml`, read by `JCode::constraintUse()` into
`GeomConstraintUse` (`include/tdat/GeomConstraintUse.H`); no code name in C++ (#1483):
- `ConstraintKinds`: `fixed, bond, angle, torsion`, or `none` (with `SupportsConstraints` false);
- `ConstraintRuntypes`: the run types whose input takes them. For any other `DeckWriter` writes
  no `.con` file, so the writer never sees them, and the editor's note and Verify (finding
  `constraints`) say so. ECCE-QM leaves GeoVib out: its frequencies would be at a constrained geometry;
- `ConstraintsNotUsed`: `run type: text; run type*: text`, the code's own reason.

Missing keys (an older pack) mean all kinds in Geometry and GeoVib. The file holds every kind:
one that the code does not take is named in the note, and its `ai.` script must skip it.
Nothing refuses: a warning never blocks. Table test: `tests/geomconstraint/constraint_use_test.py`.

The dummy atom X is shaped "Lone" in the Build panel, and `FragUtil::addToNub` returns
without doing anything for a Lone shape, so X could not be put on an open site;
`SGFragment::addAtom` now adds it to a nub as Terminal.

**Where it is shown (#461).** The Calculation Editor's Notes row (`CalcEd::updateNotes`, full width under the
Theory/Runtype row) holds the constraint/scan line, "Symmetry off" and the "Not ready: ..." reason together and is
replaced on every change. It has a minimum width of 1 and is wrapped at the grid's width, so a long scan line never
widens the editor. The message pane stays the log.
