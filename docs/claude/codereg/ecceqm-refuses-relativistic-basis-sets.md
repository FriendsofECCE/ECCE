---
type: pitfall
title: "The library offers X2C/ZORA/DKH basis sets to every code; ECCE-QM refuses them by name in ai.ecceqm"
area: codereg
paths: ["scripts/parsers/ai.ecceqm", "scripts/parsers/ai.orca", "tests/ecceqm/relativistic_basis_test.py", "data/admin/basissets/other_segmented"]
issues: []
---
Nothing in the `.edml` or the library data says which Hamiltonian a basis set
was contracted for, so the Basis Set Tool offers x2c-*, SARC-ZORA/DKH, *-DK,
*-DKH (and ANO-RCC) to every code. ECCE-QM has only the non-relativistic
Hamiltonian: HI in x2c-TZVPall gave 1.346 Å, 5379 cm⁻¹ (def2-TZVP 1.616 Å).

Hiding the sets would need a new per-set field and an `.edml` rule read by
C++; the existing way is a generator warning (`ai.<code> warning [anchor]`),
which the Input Checker shows on the anchored deck line and which stops the
launch. `ai.ecceqm`'s `verifyRelativisticBasis` judges the `basis <name>`
line std2ECCEQM writes. A mix of sets is written as `basis custom` and is not
judged. ORCA, which has the Hamiltonians, warns on a mismatch in either
direction instead (`ai.orca` `verifyRelativisticBasis`, `[Relativistic]`).
ANO-RCC is left alone on purpose: for light elements it works without DKH,
and a refusal stops the launch, so only sets that give nonsense without
their Hamiltonian are refused.
