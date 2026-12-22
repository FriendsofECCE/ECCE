---
type: map
title: "ECCE-QM density fitting (#1472): one fitted energy from SCF to CPHF, which sets, where the option travels"
area: codereg
section: "ECCE-QM engine"
paths: ["src/qm/df.cpp", "src/qm/df.hpp", "src/qm/scf.cpp", "src/qm/gradient.cpp", "src/qm/hessian.cpp", "include/tdat/DensityFitting.H", "scripts/parsers/ai.ecceqm", "scripts/parsers/ECCE-QM.expt", "scripts/parsers/verifyinput", "scripts/codereg/ecceqmtheory.py", "scripts/codereg/ecceqmtheory.dlg", "data/admin/basissets/def2-universal-jkfit.BAS", "tests/qm/df_test.py", "tests/qm/df_hessian_test.cpp", "tests/qm/df_deck_test.py"]
issues: [1472]
---
* **Everything belongs to the fitted energy**: `DfStore::jk` (SCF), `gradient`,
  `hessian` (second derivatives at fixed orbitals and derivative Fock matrices)
  and `DfResponse` (CPHF). A part left exact would give a gradient or Hessian
  of no energy at all; the finite-difference tests are the guard.
* **A new orbital basis** goes in `kPairings` (`df.cpp`) and `ECCEQM_FITTED`
  (`verifyinput`) after `df_test.py`'s reactions have been run with it. The
  fitting set is always read from the library, never from the `basis_data` of
  the deck, so the job needs `ECCE_BASIS_DIR` (`gensub` sets it).
* **Ghost centres** carry fitting functions, since the auxiliary basis is built
  on the same molecule. All decks of a counterpoise job are copies of one deck,
  so they share the option.
* **Mixing fitted and exact energies**: `densityFittingNote()` adds "(density
  fitting)" to the method name where ECCE gathers energies (Compare Energies,
  Compare Forces, the Reaction panel, workflow key data, the method key of
  ecce-thermo), so their existing "method differs" checks see it. Compared
  scans each have their own zero and are not checked.
* Fitted Coulomb energies are always too low, fitted exchange too high in
  energy; at Hartree-Fock the two partly cancel, for B3LYP less so. That is why
  STO-3G is 0.36 mEh per atom off at B3LYP and 0.13 at HF for H to Cl, and 1.8 for
  Br. It belongs to the atoms: reactions of one level change by at most 0.3
  kJ/mol, Br included. So the size of the error does not show whether the SCF
  found the same state; `state_sweep.py` starts the fitted SCF twice instead,
  from atoms and from the exact orbitals.
* The dipole derivatives of a finite-difference check show the SCF's
  convergence, not the code: use `conv_grad 1e-10` (the plateau rule accepts ten
  times it).
