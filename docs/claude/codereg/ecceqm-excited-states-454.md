---
type: pitfall
title: "ECCE-QM excited states: the exchange needs a density that is not symmetric, and weightPercent doubles weights by label"
area: codereg
paths: ["src/qm/excited.cpp", "src/qm/integrals.cpp", "src/tdat/chemistry/ExcitedStates.C", "tests/qm/excited/excited_test.py"]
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
