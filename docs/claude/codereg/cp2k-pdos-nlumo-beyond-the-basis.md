---
type: pitfall
title: "CP2K PDOS NLUMO above basis functions minus occupied orbitals aborts the run after a converged SCF (Cholesky failure in the OT eigensolver)"
area: codereg
section: "Pitfalls found more than once (check for siblings)"
paths: ["scripts/parsers/ai.cp2k", "tests/cp2k_features/run_tests.py"]
issues: [704, 783]
---
Found by running the deck ai.cp2k writes for one water molecule in an 8 Å box with
**Density of states by element** on (CP2K 2025.1): the SCF converges, then
`calculate_projected_dos` -> `ot_eigensolver` -> `make_basis_sv_dbcsr` stops with
`[ABORT] Cholesky decompose failed: the matrix is not positive definite or ill-conditioned`.
The dialog's default NLUMO 50 asks for more empty orbitals than exist: DZVP-MOLOPT
gives O 13 and H 5 spherical functions, 23 in all, 4 occupied, so 19 at most. The
2-atom silicon cell has 22. Every earlier PDOS run had NLUMO 10 typed by hand, so the
default never ran on a small system.

ai.cp2k now counts the spherical functions of each kind's basis entry (after the set
count, each set line is `n lmin lmax nexp` and one shell count per l) and the valence
electrons from the potential's `-qN`, and lowers NLUMO to basis functions minus
occupied alpha orbitals, with a warning; -1 (all) is left alone. If either count is
unknown (a basis entry it cannot parse), the value is written unchanged.
