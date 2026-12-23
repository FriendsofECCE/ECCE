# Excited states of ECCE-QM against ORCA

`excited_test.py ECCE_QM_EXE [--table]` (ctest `qm_excited`) runs the
calculations of `cases.py`, singlets and triplets, and compares them with
`oracle.json`, ORCA 6.1.1's numbers. `gen_oracle.py ORCA_EXE WORK_DIR` made that
file from the decks in `orca/`.

Settings that make the two comparable: no resolution of the identity (`NORI`),
all electrons excited (`NoFrozenCore`; ORCA freezes the core otherwise), VWN5 in B3LYP and in the LDA (`LSD`), fixed
geometries. The grids are each program's own: ORCA's DEFGRID3, ECCE-QM's
default for the SCF and 50 x 194 for the kernel.

| calculation (def2-SVP) | states per spin | largest energy difference, Eh | oscillator strengths |
|---|---|---|---|
| water HF (CIS) | 5 | 4.4e-7 | 0.00 % |
| water SVWN | 5 | 2.3e-6 | 0.02 % |
| water PBE | 5 | 8.5e-6 | 0.01 % |
| water B3LYP | 5 | 3.1e-5 | 0.01 % |
| formaldehyde HF (CIS) | 5 | 4.2e-7 | 0.01 % |
| formaldehyde PBE | 5 | 1.4e-5 | 0.02 % |
| formaldehyde B3LYP | 5 | 1.7e-5 | 0.09 % |
| butadiene HF (CIS) | 4 | 5.4e-7 | 0.00 % |
| butadiene B3LYP | 4 | 5.1e-6 | 0.00 % |
| water HF, full (TD-HF) | 5 | 5.8e-7 | 0.00 % |
| water PBE, full | 5 | 9.1e-6 | 0.02 % |
| water B3LYP, full | 5 | 3.1e-5 | 0.02 % |
| formaldehyde HF, full (TD-HF) | 5 | 5.0e-7 | 0.01 % |
| formaldehyde B3LYP, full | 5 | 1.8e-5 | 0.03 % |
| butadiene B3LYP, full | 4 | 9.6e-6 | 0.02 % |
| NH2 UHF (CIS) | 5 | 5.2e-7 | 0.01 % |
| NH2 UPBE | 5 | 1.3e-5 | 0.10 % |
| NH2 UB3LYP | 5 | 1.4e-5 | 0.02 % |
| CH3 UB3LYP | 6 | 7.2e-6 | 0.00 % |
| NH2 UHF, full (TD-HF) | 8 | 4.5e-7 | 0.01 % |
| NH2 UB3LYP, full | 5 | 1.4e-5 | 0.01 % |

"Full" is `excited_method full`. The states of the radicals are
unrestricted, and <S^2> agrees within 1e-4. Butadiene in TD-HF has an imaginary triplet
root, in ORCA too; the test checks that this is said.

Limits of the test: 1e-5 Eh for HF, 5e-5 Eh for DFT, 1 % for the strengths.
ORCA prints the energies to 1e-6 Eh. The test also checks density fitting
against the exact integrals and the inputs that are refused.
