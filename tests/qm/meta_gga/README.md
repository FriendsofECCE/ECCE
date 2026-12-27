# Meta-GGAs in ECCE-QM: reference numbers

`meta_gga_test.py ECCE_QM_EXE` (ctest `qm_meta_gga`).

Energies in hartree from Psi4 1.11 (libxc 7.2.2), def2-SVP, exact integrals
(`scf_type pk`), 250 radial x 974 angular points, no pruning, geometries as in
the test:

| Molecule | r²SCAN | TPSS | TPSSh |
|---|---|---|---|
| water | -76.31731237417571 | -76.36003550469219 | -76.35311401834375 |
| formaldehyde | -114.34729354975076 | | |
| methyl, doublet, UKS | -39.780284655502506 | | -39.81483644883223 |

Psi4 input (per molecule, `reference uks` for methyl):

    set { basis def2-svp; scf_type pk; e_convergence 1e-11; d_convergence 1e-9
          dft_radial_points 250; dft_spherical_points 974; dft_pruning_scheme none
          dft_basis_tolerance 1e-15; ints_tolerance 1e-14 }
    energy('r2scan')        # or tpss, tpssh

* On the same 250/974 grid ECCE-QM (libxc 5.2.3) agrees to 4e-9 (water, all three)
  and 6e-8 (methyl). On its default grid for meta-GGAs (150 x 590, pruned) the
  largest difference is 4e-7 (methyl TPSSh); limit 1e-5.
* r²SCAN on 99 radial points was 1-3e-6 from the converged grid, in Psi4
  (unpruned 99/590: water 1.5e-6, formaldehyde 3.4e-6) as in ECCE-QM; hence 150.
* Water r²SCAN optimised (Psi4, `g_convergence gau_verytight`): -76.317468488;
  frequencies 1652.485, 3818.183, 3920.159 cm-1. ECCE-QM: 7.7e-8 Eh higher,
  frequencies (finite differences of the gradient) within 0.6 cm-1; limit 2 cm-1.
* D3(BJ) dispersion energy of the water above from ORCA 6.1.1
  (`! TPSS D3BJ def2-SVP NORI`, likewise TPSSh, r2SCAN): -0.000420443,
  -0.000368583, -0.000084839; ECCE-QM gives the same digits.
* Gradients against five-point differences of the own energy: up to 5e-9
  hartree/bohr (RKS, UKS, ROKS); limit 1e-7.
