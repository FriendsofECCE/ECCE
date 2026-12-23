# Range-separated hybrids in ECCE-QM: reference numbers

`range_separated_test.py ECCE_QM_EXE` (ctest `qm_range_separated`).

Energies in hartree from ORCA 6.1.1, def2-SVP, geometries as in the test:

| Molecule | CAM-B3LYP | wB97X | LC-wPBE |
|---|---|---|---|
| water | -76.329758123577 | -76.337690212621 | -76.312051867339 |
| formaldehyde | -114.364221240040 | -114.381176618050 | -114.330678608822 |
| hydroxide, charge -1 | -75.634884733170 | -75.641125251519 | -75.614453018115 |
| methyl, doublet, UKS | -39.777901198010 | -39.790915555697 | -39.781015086842 |

ORCA input: `! RKS CAM-B3LYP def2-SVP NORI DefGrid3 VeryTightSCF` (`UKS` for
methyl). For the other two the name goes into a block, so that ORCA uses libxc:

    %method method dft functional hyb_gga_xc_wb97x end
    %method method dft functional hyb_gga_xc_lc_wpbe_whs end

* **wB97X**: ORCA's own keyword `wB97X` gives water -76.337685721879 and
  hydroxide -75.641120768532, 4.5e-6 above the same functional from libxc, on
  any grid. ECCE-QM uses libxc and agrees with the libxc number.
* **LC-wPBE**: libxc has the form of Vydrov and Scuseria
  (`hyb_gga_xc_lc_wpbe`) and that of Weintraub, Henderson and Scuseria
  (`hyb_gga_xc_lc_wpbe_whs`), both with omega 0.4. The first is 3 to 11 mEh lower
  here and its energy has small steps: gradients were off by up to 3e-5
  hartree/bohr and the energy of hydroxide moved by 1e-5 with the grid. ECCE-QM
  uses the second.
* Largest difference to ORCA: 6.1e-6 (formaldehyde, wB97X); limit 1e-5.
* Gradients against five-point differences of the own energy: 6e-9 hartree/bohr;
  limit 1e-7.
