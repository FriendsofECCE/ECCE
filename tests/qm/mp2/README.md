# MP2 in ECCE-QM: reference numbers

`mp2_test.py ECCE_QM_EXE` (ctest `qm_mp2`, #1570).

Total energies in hartree from Psi4 1.11, exact SCF (`scf_type pk`), MP2
conventional (`mp2_type conv`) or density-fitted (`mp2_type df`) with the
`-RIFIT` sets as the Basis Set Exchange gives them (the files ECCE's library
was made from; Psi4's built-in `cc-pvdz-ri` agrees to all digits). Frozen core
unless marked "all"; spherical functions; geometries as in the test.

| Molecule | Basis | Conventional | Density-fitted |
|---|---|---|---|
| water | cc-pVDZ | -76.2284380332 | -76.2284228966 |
| water, all electrons | cc-pVDZ | -76.2307756172 | -76.2307604362 |
| water | cc-pVTZ | -76.3186344015 | -76.3186087311 |
| water | def2-SVP | | -76.1620382134 |
| water | 6-31G* | -76.1937183244 | |
| methyl, doublet, UMP2 | cc-pVDZ | -39.6904044619 | -39.6903716372 |
| OH, doublet, UMP2 | cc-pVDZ | -75.5428219642 | |
| HF dimer | cc-pVDZ | -200.4518139494 | -200.4518044747 |
| HF monomer A + ghost B | cc-pVDZ | -100.2218372405 | -100.2218331164 |
| HF monomer B + ghost A | cc-pVDZ | -100.2237891033 | -100.2237853924 |

Water cc-pVDZ, frozen core, conventional: SCF -76.0267720534, same-spin
-0.0507168939, opposite-spin -0.1509490860. The counterpoise-corrected HF dimer
interaction is -16.246 kJ/mol (conventional) and -16.241 kJ/mol (fitted).
ECCE-QM agrees with every number to 1e-10 Eh; the test allows 1e-6.

Psi4 input (per case; `reference uhf` for the doublets, `Gh(F)` for a ghost):

    molecule { 0 1
      O 0 0 0.1173 ...
      units angstrom; no_reorient; no_com; symmetry c1 }
    set { basis cc-pvdz; scf_type pk; mp2_type conv; freeze_core true; puream true
          e_convergence 1e-11; d_convergence 1e-9; ints_tolerance 1e-14 }
    # for mp2_type df: basis_helper(<the BSE cc-pVDZ-RIFIT file>, key="DF_BASIS_MP2")
    energy('mp2')

Timing, one core (nerdegg, Intel i7-4930K, ecce-qm Release build, whole run including the SCF):
water/cc-pVTZ (58 functions) takes 0.45 s with exact integrals (MP2 step
0.19 s) and 0.29 s density-fitted (MP2 step 0.03 s); benzene/cc-pVDZ fitted
(114 functions) 6.1 s, of which MP2 0.5 s; benzene/cc-pVTZ fitted (264
functions) 86 s, of which MP2 4.8 s. With fitting the SCF, not MP2, sets the time.
