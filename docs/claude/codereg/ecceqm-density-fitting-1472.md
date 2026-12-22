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
* **A sweep failure does not say which run is wrong**: the reference is the
  fitted SCF started from the exact orbitals, so it inherits their state, and
  dE has no sign. Twisted ethylene (HF/6-31G*) and square cyclobutadiene
  (HF/STO-3G) looked like a fitted SCF 30 mEh too high; the exact one was. An
  occupied/empty degenerate pair gives two solutions, one orbital or its 45
  degree mixture, and rounding or the orientation chooses. Of 40 starts with
  the atoms moved by 1e-7 to 1e-4 A, exact and fitted both end high in the same
  2 (ethylene) and 1 (cyclobutadiene); of 40 orientations in the same 5 and 2.
* **The SCF has no stability check**, exact or fitted, and the high solution
  holds when the atoms move by 0.01 A or the pair is turned by 5 degrees.
  Starting again with HOMO and LUMO turned by 45 degrees and keeping the lower
  energy finds the lower one in 10 to 20 cycles. Not built in: it would change
  exact results too. `density_fitting_note` is written for both solutions.
* The dipole derivatives of a finite-difference check show the SCF's
  convergence, not the code: use `conv_grad 1e-10` (the plateau rule accepts ten
  times it).
