---
type: pitfall
title: A structure change must not reset Theory Details values
area: codereg
paths: [src/apps/calced/CalcEd.C, src/apps/metadyn/MetaEd.C]
issues: [1379, 1381]
---
When the Calculation Editor opens a calculation whose structure is newer than
its input (any Builder save, e.g. `fragments auto`), the `isFragmentNew()`
branch of `CalcEd::doSetContext` used to replace every stored GUI value with
an empty set. The next save regenerated the deck from defaults, so dispersion
(D3BJ), grid and convergence settings silently vanished. Only `ES.Runtype.*`,
`ES.Theory.UseSymmetry` and orbital-guess keys depend on the structure; keep
the rest. `MetaEd.C` keeps every value (#1381): no MetaDyn detail key refers
to atoms. Test: `apps_calced_runtype_keeps_theory`;
`tests/apps/metaed_structure_keeps_details_test.py` cannot run while MetaEd
aborts on any calculation (no `Metadynamics` resource type, so `JCode` looks
for a `Metadynamics.edml` that does not exist).
