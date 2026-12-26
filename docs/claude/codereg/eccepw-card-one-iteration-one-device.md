---
type: pitfall
title: ECCE-PW on a card - bands, occupations and density of one iteration come from one device
area: codereg
paths: [src/pw/scf.cpp, src/pw/gpu_scf.cpp]
issues: [1544]
---
After a failure of the card in the density the whole iteration must be done again on the processor: solving
the bands alone leaves the occupations of the card's bands. Convergence needs `davidson().converged` at every
k-point, as the processor may start from bands far away and stop after 40 passes. `run_tests.py ... card host`
forces failures at every stage. Forces of a molecule still move by 1e-6 Ry/bohr at an SCF limit of 1e-11 Hartree;
compare them at 1e-13. Run with `OMP_WAIT_POLICY=passive`: spinning threads on a busy computer take ten times as long.
