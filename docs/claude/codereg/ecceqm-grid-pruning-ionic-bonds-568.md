---
type: pitfall
title: "ECCE-QM DFT grid: pruning by Bragg radius breaks gradients of short ionic bonds to Li/Na/Mg (#568)"
area: codereg
section: "ECCE-QM engine"
paths: ["src/qm/grid.cpp", "src/qm/xc.cpp", "tests/qm/gradient_test.py"]
issues: [568, 248]
---
`make_grid` prunes each atom's angular grid in bands measured in that atom's
Bragg radius. Li, Na and Mg have large radii (1.45-1.80 A), so a band that
ends at one Bragg radius reaches into the partner's core in LiF, NaF or MgO.
With half the Lebedev points out to 1.0 R (the #248 scheme) LiF B3LYP/6-31G*
at 1.5536 A had energy 7e-5 Eh too high and an analytic gradient with the
wrong sign (-3.3e-4 against a central difference of +1.9e-4; NWChem xfine
+3.53e-4); the optimiser stalled. NaF and MgO were off by 2.5e-4 and 1.1e-4.
The full grid now starts at 0.5 R; those molecules then match the unpruned
grid. First-row covalent molecules hardly notice (<=1e-9 Eh).

The gradient follows the grid since #1250 (points and Becke weights,
ecceqm-grid-weight-derivatives-1250.md), so a gradient that is off by more
than 1e-7 from central differences is an error, not grid noise.

Diagnose with central differences of the energy (step 1e-3 bohr) on the
default grid, `grid_prune false`, and a finer grid: an error that vanishes
unpruned is pruning, one that shrinks with the grid is in the grid terms, one
that HF shows too is the integrals.
