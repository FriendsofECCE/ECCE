---
type: pitfall
title: A Builder save that only moves atoms keeps the calculation Ready
area: codereg
paths: [src/apps/builder/Builder.C, src/dsm/edsiimpl/ChemistryTask.C, src/dsm/edsiimpl/DeckWriter.C, src/apps/calced/CalcEd.C, tests/apps/builder_keep_ready_test.py]
issues: [1580]
---
`ChemistryTask::fragment(Fragment*)` always sets the state to Created, and the
editor's `isFragmentNew()` branch then drops every `ES.Runtype.*` value (a
Raman tick, scan settings). `Builder::doSave` therefore compares the stored
structure with the new one first (`DeckWriter::atomsChanged`: count, element
order, charge; the multiplicity through `p_spinChanged`, set by the script's
`mult`/`charge`). When only coordinates changed it calls
`DeckWriter::makeReadyIfComplete` after `saveConstraints()`: the same
generator the editor's Save runs, so the deck is newer than the structure and
the editor's reset branch never fires. A hand-edited deck (`InputMark`) is
not rewritten; that case still goes to Created. Multiplicity is stored on the
calculation at once by the Builder, so it cannot be compared at save time;
a new Builder control that changes it must set `p_spinChanged` too.
Test: `apps_builder_keep_ready`.
