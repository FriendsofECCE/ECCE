---
type: pitfall
title: "ECCE-QM: screen Fock derivatives with one density, not with a product of two"
area: codereg
section: "ECCE-QM engine"
paths: ["src/qm/hessian.cpp", "src/qm/gradient.cpp", "tests/qm/linear_hessian_test.py", "tests/qm/weak_hessian_test.py"]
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
`hessian_note`. The fixed DFT grid leaves up to 1e-2 hartree/bohr^2 for
elements to Ar and 0.03 to 0.6 for heavier ones, where bends were
wrong by 20 cm-1 (TiO2) to 300 cm-1 (ZnF2); above 0.02 the run now takes finite
differences. Below it a very soft mode can still be wrong: Ar2
(B3LYP-D3/def2-TZVP, error 5e-3) gave 49i cm-1, by finite differences 33.
Nearly all of the error sits in the diagonal atom blocks: setting H(A,A) to
minus the sum of H(A,B) brought TiO2 and GeH4 within 1 cm-1 of finite
differences. `check_fixed_grid` compares the two choices: where a frequency
differs by 2 cm-1 or more the run takes finite differences (ordinary molecules
differ by up to 0.5 cm-1 and keep the analytic Hessian). 9.8 moves the grid with
the atoms instead; the gradient of 9.7 does not include the weights'
derivatives, so that cannot be taken over alone.
