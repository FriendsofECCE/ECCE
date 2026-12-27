---
type: map
title: "ECCE-QM MP2 (#1570): energies only, frozen core by noble gas minus ECP, RI sets paired by orbital basis"
area: codereg
section: "ECCE-QM engine"
paths: ["src/qm/mp2.cpp", "src/qm/mp2.hpp", "src/qm/input.cpp", "src/qm/output.cpp", "src/qm/main.cpp", "src/qm/df.cpp", "scripts/parsers/ai.ecceqm", "data/admin/basissets/cc-pvdz-rifit.BAS"]
issues: [1570]
---
* **No gradient**: every runtype but `energy` is refused in `mp2_refusals`
  (`input.cpp`), at parse time, before any SCF. A new run type must not slip
  past it: the HF gradient would be used silently for an MP2 job.
* **`method mp2` becomes `hf` + `r.mp2.on`** in the parser; the output prints
  `method mp2` from the Mp2Result, not from `scf.method`. Code that branches on
  `scf.method == "hf"` sees an MP2 job as HF, which is what it is up to the MP2 step.
* **Reference**: open shell without a prefix -> UHF (the default for HF would
  be ROHF, which MP2 here does not support); `romp2` with multiplicity > 1 is
  an error.
* **Frozen core** counts noble-gas cores minus `Atom::core` (ECP electrons);
  ghosts have Z = 0 and freeze nothing, as in Psi4, so counterpoise monomers
  correlate the same orbitals as in the dimer.
* **RI sets** (`kRiSets` in `mp2.cpp`) are separate from the JK sets of the SCF
  (`kPairings` in `df.cpp`); `DfStore`/`JointBasis` take the set name. A new
  pairing needs a Psi4 check: Psi4's built-in `cc-pvdz-ri` equals the BSE file.
* **energy_total is the MP2 total** in the output and in `results.h5`; the HF
  energy is `energy_scf`. Importers that read `energy_total` get MP2.
* Verified against Psi4 1.11 to 1e-10 Eh (`tests/qm/mp2`).
* **Editor side**: MP2 is its own Theory (`category="MP2"` in ECCE-QM.edml, run type
  Energy only), not a functional. `ecceqmtheory.py` and `.dlg` grey D3, solvent, IVO,
  excited states and the ROHF choice for it; `ai.ecceqm` drops those settings anyway,
  as a stored tick outlives the category. `MP2AllElectrons` and `MP2Fitting` are stored
  as the opposite of the engine defaults being written: only 1 and 0 reach the deck.
  The importer reads `mp2_frozen_core` and `mp2_density_fitting` back; `energy_mp2` is
  matched by `^energy_mp2\s` so it does not catch `energy_mp2_correlation`.
  Test: `tests/qm/mp2_deck_test.py`.
