# Exchange and correlation apart in ECCE-QM: reference numbers

`xc_parts_test.py ECCE_QM_EXE` (ctest `qm_xc_parts`, #1570).

Psi4 1.11 (libxc 7.2.2) on nerdegg, `psi4_xc_ref.py` beside this file: exact
integrals (`scf_type pk`), 250 radial x 974 angular points, no pruning. After the
SCF, on its density, the functional's exchange part alone and its correlation
part alone are integrated by a Psi4 `VBase` built from an exchange-only and a
correlation-only superfunctional (PBE0: 0.75 GGA_X_PBE and GGA_C_PBE); the exact
exchange -1/2 sum_s tr D_s K_s and J come from a Psi4 `JK` object. Psi4's own
SVWN has VWN-RPA, so the H-atom SVWN reference is an SCF with LDA_X + LDA_C_VWN
(VWN5), as in ECCE-QM. Energies in hartree:

| Case | E_x (DFT) | E_c (DFT) | exact exchange |
|---|---|---|---|
| water def2-SVP HF | | | -8.958730629 |
| water def2-SVP PBE | -8.937286513 | -0.330989965 | -8.952705606 |
| water def2-SVP PBE0 | -6.704206548 | -0.331500489 | -8.957584145 |
| water def2-SVP TPSS | -9.028578409 | -0.333167237 | -8.958782194 |
| methyl def2-SVP UKS PBE0 | -4.618140426 | -0.263643624 | -6.212107004 |
| H aug-cc-pV5Z UKS PBE | -0.301755561 | -0.005707557 | -0.306825922 |
| H aug-cc-pV5Z UKS PBE0 | -0.227303197 | -0.005798494 | -0.308651675 |
| H aug-cc-pV5Z UKS SVWN | -0.256413914 | -0.021657942 | -0.298379207 |

* ECCE-QM (libxc 5.2.3) on the same grid agrees to 1.2e-8 or better in every
  number (water PBE exact exchange 1.2e-8, all H-atom numbers 1e-9); limit 1e-6.
* The H atom needs no reference program: for one electron the exact exchange is
  -J and the correlation zero. UHF/aug-cc-pV5Z gives -0.4999948 (exact -0.5),
  Psi4 the same digits; in ECCE-QM `energy_exchange_exact` = -`energy_coulomb`
  to 1e-9 for every method (the exact exchange is taken from the final orbitals,
  J from the SCF's last density).
* The sum of the two parts equals `energy_xc` to 1e-8 (water PBE 1.3e-8).
