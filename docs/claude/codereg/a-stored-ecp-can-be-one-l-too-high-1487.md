---
type: pitfall
title: "A stored calculation keeps its ECP: old ones are one l too high, and a missing ul line does not prove it"
area: codereg
paths: ["scripts/parsers/verifyinput", "scripts/parsers/wrNWChemGBS.py", "src/dsm/edsiimpl/DavCalculation.C", "tests/ecplibrary", "data/admin/basissets"]
issues: [1487]
---
Up to 9.7.0 LANL2TZ(+/f), LANL08, modified LANL2DZ and the def2-*-ecp entries
stood one l too high in the library: local channel without rows, its numbers
under s, those of s under p. The library is corrected; a calculation, and a
copy of it, holds its own copy of the potential.

In the stored basis the first channel has **no rows**. The deck does not show
that: `wrNWChemGBS.py` drops terms with coefficient 0, so the right Stuttgart
potentials (SDD, STUTTGART_*, cc-pVnZ-PP, vDZP; local part `2 1.0 0.0`) give a
deck without `ul` as well. `nwchemOldEcp()` in `verifyinput` therefore compares
the deck's numbers with the library shifted by one l; `tests/ecplibrary/
old_potential_test.py` runs both forms of every potential through it.

ORCA's and Gaussian's writers go by position: their decks were right.
Nothing is corrected at reading (as `forgetUncoveredEcp()` does for a name),
because a finished calculation must show what it ran with.
