---
type: pitfall
title: "ECCE-QM: screen Fock derivatives with one density, not with a product of two"
area: codereg
section: "ECCE-QM engine"
paths: ["src/qm/hessian.cpp", "src/qm/gradient.cpp", "src/qm/xc.cpp", "src/qm/grid.cpp", "tests/qm/linear_hessian_test.py", "tests/qm/weak_hessian_test.py"]
issues: [394]
---
An energy term contracts an integral with D x D, a Fock (derivative) matrix with
one D. In `rhf_hessian` both come from the same loop but need separate tests:
`energy` (product, second derivatives) and `fock` (largest single block, `ip1`).
With the product test for both, the one-centre quartets (s p|s s) of an atom at
an inversion centre survived or not by rounding noise in the vanishing s-p
block of D. The four derivatives of a one-centre quartet cancel, so dropping some
of them shifts the Fock derivative: CO2, CS2, C3O2, BeCl2 had wrong bending
and antisymmetric stretching frequencies that changed with the thread count.

The check is cheap: summed over atoms, the Fock derivatives at fixed density
and the skeleton Hessian vanish (1e-9 or better) before any DFT grid term.
`check_invariance` tests that, then the whole Hessian against translation and
rotation; above the limit the run takes finite differences and says so in
`hessian_note`. Moving is checked to 1e-5 with DFT and a solvent too; turning
only to 2e-2, because the grid does not turn with the molecule and the finite
differences share that error.

**The DFT grid moves with the atoms in the Hessian**, as in the gradient
(`XcIntegrator::hessian_terms`, `BeckePartition::add_hessian`). Held still it
left up to 1e-2 hartree/bohr^2 for light elements and 0.03 to 0.3 for 3d
metals: more than the force constant of a weak bond, so Ar2 got an imaginary
frequency (-48.9 instead of 32.7 cm-1). By construction the DFT terms now pass
the moving check, so an error in them shows only against finite differences
(`tests/qm/weak_hessian_test.py`, `qm_unit` for the weights), and an error of
the smaller response grid (50 x 194, 302 points beyond argon) not at all there.
