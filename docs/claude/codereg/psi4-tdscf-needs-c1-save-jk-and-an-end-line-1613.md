---
type: pitfall
title: "Psi4 excited states: tdscf_excitations must be imported, needs save_jk, shares states between irreps, and its desc block must end before the total energy (#1613)"
area: codereg
paths: ["packs/Psi4/parsers/ai.psi4", "packs/Psi4/parsers/psi4.desc", "packs/Psi4/parsers/psi4.results", "tests/packs/psi4_pack_test.py"]
issues: [1613]
---
Four things that each made a TD run fail or come out wrong, Psi4 1.11:

- **Not in the input's namespace.** `tdscf_excitations(wfn, ...)` in a psithon input is a
  NameError; the input imports it from `psi4.driver.procrouting.response.scf_response`,
  as Psi4's own `tdscf-5` test does.
- **`save_jk true`.** Without it the SCF frees its JK object and tdscf stops with
  "RHF::twoel_Hx: JK object is not initialized".
- **Symmetry splits the states.** With a point group, `states=N` is shared out over the
  irreps (water, C2v, 5 states: 2+1+1+1), not the lowest N, and the printed contributions
  number orbitals within each irrep ("2b2 -> 4a1"). ai.psi4 writes `symmetry c1` for a TD
  run: the lowest N, and the numbers are MO numbers. psi4.results drops the transitions of
  an output with irrep labels other than `a`.
- **One open block at a time.** The monitor checks no Begin while a block is open, so a TD
  block that ran on to `*** Psi4 exiting` would swallow `ECCE total energy` (TE). The input
  prints `ECCE excited states end` after tdscf; the entry ends there (or at the exit line, for
  an output made outside ECCE, which has no TE line anyway).

Psi4's squares of the coefficients add up to 1 (TDA `Xssq`, full `Xssq - Yssq`), so
`EXCISYM` is lower-case `singlet`/`triplet`: the UV/Vis panel doubles the weights of
`Singlet`/`Triplet` (for codes whose squares add up to 1/2). The table has eV to 5 decimals
and f to 4.
