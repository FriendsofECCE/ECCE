# 2-butene rotation barrier against ORCA (#1198)

Same fixed geometries for both programs (trans-2-butene, planar and one half
turned 90 degrees; no optimisation), B3LYP/6-31G*, charge 0, singlet.
`python3 gen_butene.py DIR` writes `planar.qm`, `twisted.qm` (ECCE-QM) and
`{planar,twisted}_{rks,uks}.inp` (ORCA).

ORCA 6.1.1 (TightSCF; the UKS runs start from HOMO/LUMO rotated by 45 degrees):

    orca twisted_uks.inp > twisted_uks.out        # likewise the other three

ECCE-QM (after a build; `planar.qm` and `twisted.qm` carry `guess_mix true`):

    ecce-qm twisted.qm | grep -E '^(energy_total|s_squared|broken_symmetry) '
    sed 's/^method ub3lyp/method rb3lyp/; /^guess_mix/d' twisted.qm > twisted_closed.qm   # closed shell
    sed 's/^multiplicity 1/multiplicity 3/; /^guess_mix/d' twisted.qm > twisted_t.qm

ORCA numbers (Eh; the same-grid differences with ECCE-QM are expected to be a few 1e-5):

| geometry, state        | energy           | <S2>   |
|------------------------|------------------|--------|
| planar, closed (RKS)   | -157.103378780   | 0      |
| planar, UKS from guess | -157.103381833   | 0.000  |
| twisted, closed (RKS)  | -156.946159792   | 0      |
| twisted, broken symm.  | -156.991240609   | 1.0105 |
| twisted, triplet (UKS) | -156.989793741   | 2.0042 |

Barrier (twisted - planar): closed 0.157219 Eh = 412.8 kJ/mol; broken symmetry
0.112141 Eh = 294.4 kJ/mol. Yamaguchi J = (E_BS - E_T)/(<S2>_T - <S2>_BS)
= -0.001447/0.9937 = -0.00146 Eh. 
ECCE-QM (2026-12-23): closed 412.9, broken symmetry 294.4 kJ/mol, <S2> 1.0105, triplet 2.0042.
Its energies lie a constant 2e-4 Eh above the table: ORCA uses RIJCOSX for hybrids by default.
With `NORI DefGrid3` ORCA gives -157.103174848 (planar, closed) and -156.945923654 (twisted,
closed); ECCE-QM -157.103173969 and -156.945923751.
