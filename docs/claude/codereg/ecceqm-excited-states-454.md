---
type: pitfall
title: "ECCE-QM excited states: the exchange needs a density that is not symmetric, and weightPercent doubles weights by label"
area: codereg
paths: ["src/qm/excited.cpp", "src/qm/integrals.cpp", "src/tdat/chemistry/ExcitedStates.C", "scripts/parsers/ecceqm.excited", "scripts/codereg/ecceqmtheory.py", "scripts/parsers/cpfrag.py", "tests/qm/excited/excited_test.py"]
issues: [454]
---
- The CPHF response code symmetrises the first-order density, which gives A + B.
  CIS and TDA need A alone: K of W C^T. `EriStore::jk` takes symmetric matrices
  only; `jk_mixed` also takes antisymmetric ones.
- `XcIntegrator::kernel` returns twice what a spin-adapted state needs, both
  for a singlet (one channel) and a triplet (two channels, opposite densities).
- Coefficients are normalised to sum c^2 = 1. `ExcitedStates::weightPercent`
  doubles the weight when the label starts with "Singlet" or "Triplet".
- ORCA freezes the core in CIS and TDA by default: compare with `NoFrozenCore`.
- So `ecceqm.excited` writes the label in lower case. A calculation that did not
  converge gets "singlet_(not_converged)", since the panel has no other place for it.
- wB97X's kernel needs more than 194 directions, in ECCE-QM (`fine_kernel`: 60 x 434)
  and in ORCA alike. ORCA's TDDFT grid is its own, coarser than DefGrid3: states up to
  2.3e-4 Eh off until `%tddft GridXC 7 IntAccXC 6.0`. Refine both grids before looking for
  a fault in the kernel, and compare sum f/E^2 over all states with the polarizability
  from the field, which does not use it.
- ORCA can miss a root of an open shell when few are asked for (NH2, UHF: a
  quartet missing with 5 roots, there with 8): ask for more before looking for a bug here.
- The label of an open-shell state is `S2=0.7612`, no "<": it is not "Doublet",
  because the state need not be one.
- `ai.ecceqm` drops the keywords wherever the engine would stop. "Unrestricted"
  holds for a singlet too (one list of states, Spin greyed): the choice is offered
  at every multiplicity, so a stored 1 is what the user sees. A multiplicity above
  1 needs the tick. A greyed setting is lost on OK, so never grey a choice whose
  stored value still matters.
- `native_test.py` compares the order of the messages too: `Enable()` calls in the
  `.py` go in the order of the widgets in the `.dlg`.
- The monitor keeps the last block of a run, so counterpoise fragments must not
  calculate states (`cpfrag.py`).
