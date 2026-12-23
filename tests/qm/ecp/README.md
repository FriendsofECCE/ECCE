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
| I atom, UHF/UKS | -296.649606475558 (not yet compared) | -297.674217137293 (not yet compared) |

Xe and Ne with B3LYP is over the limit of 1e-5 with this grid; with 250 x 974
points and no pruning the difference is -4.6e-6 (Xe alone: -1.2e-6).
