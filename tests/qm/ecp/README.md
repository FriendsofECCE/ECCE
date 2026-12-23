# Effective core potentials in ECCE-QM: reference numbers

`ecp_test.py ECCE_QM_EXE BASIS_DIR [--all]` (ctest `qm_ecp`).

Energies in hartree from ORCA 6.1.1, `NORI DefGrid3 VeryTightSCF`, def2-SVP
with def2-ECP, geometries as in the test; in brackets ECCE-QM minus ORCA
(grid 99 x 590):

| System | HF | B3LYP |
|---|---|---|
| Xe | -328.298393675531 (-9e-11) | -329.368109787972 (-2.1e-6) |
| HI | -297.231531663264 (-9e-11) | -298.294835483009 (9e-8) |
| AgH | -146.624342584448 (5e-9) | -147.504842579810 (9e-7) |
| I2 | -593.316181878783 (-7e-10) | -595.411736681615 (-1.5e-7) |
| Xe and Ne, 12 Å apart | -456.674800485392 (-3e-10) | -458.132843922726 (1.5e-5) |
| cis-PtCl2 | -1037.119993928136 (-4e-8) | -1039.319591451481 (7e-7) |
| CH3I | -336.231789129833 (-2e-10) | -337.545758412849 (2.7e-7) |
| I atom, UHF/UKS | -296.649606475558 (-9e-11) | -297.674217137293 (3e-8) |

Xe and Ne with B3LYP: the energy differs by 1.9e-5 from the sum of the two
atoms on the same grid. Ar and Ne at 12 Å, where no atom has a core potential,
give 1.7e-5, Kr and Ne 1.9e-5: this is the error of the DFT grid for two distant
atoms, not of the potential. The test allows 3e-5 for it; Hartree-Fock (-3e-10)
checks the potential at that distance.

LANL2DZ, whose potentials have r^-2 and r^-1 terms, Hartree-Fock, the basis and
the potential of the library written into ORCA's input:

| System | Distance (Å) | ORCA | ECCE-QM minus ORCA |
|---|---|---|---|
| NaF | 1.926 | -99.672408229377 | -3e-9 |
| MgO | 1.749 | -75.516841053331 | 2e-9 |
| IF | 1.91 | -110.553297145920 | -2.9e-7 |
| AgCl | 2.28 | -159.644102244118 | 7e-10 |

Turning these molecules changes the energy by less than 1e-10. Halving the
radial step (0.025) changes IF by 2e-9 and AlF by 1.6e-8.
