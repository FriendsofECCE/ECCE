---
type: pitfall
title: A structure change must not reset Theory Details values
area: codereg
paths: [src/apps/calced/CalcEd.C, src/apps/metadyn/MetaEd.C]
issues: [1379]
---
When the Calculation Editor opens a calculation whose structure is newer than
its input (any Builder save, e.g. `fragments auto`), the `isFragmentNew()`
branch of `CalcEd::doSetContext` used to replace every stored GUI value with
an empty set. The next save regenerated the deck from defaults, so dispersion
(D3BJ), grid and convergence settings silently vanished. Only `ES.Runtype.*`,
`ES.Theory.UseSymmetry` and orbital-guess keys depend on the structure; keep
the rest. `MetaEd.C` (~286) still has the old reset-all pattern.
Test: `apps_calced_runtype_keeps_theory`.
