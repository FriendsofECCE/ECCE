# Excited states of ECCE-QM against ORCA

`excited_test.py ECCE_QM_EXE [--table]` (ctest `qm_excited`) runs the
calculations of `cases.py`, singlets and triplets, and compares them with
`oracle.json`, ORCA 6.1.1's numbers. `gen_oracle.py ORCA_EXE WORK_DIR` made that
file from the decks in `orca/`.

Settings that make the two comparable: no resolution of the identity (`NORI`),
all electrons excited (`NoFrozenCore`; ORCA freezes the core otherwise), the
Tamm-Dancoff approximation, VWN5 in B3LYP and in the LDA (`LSD`), fixed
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

Limits of the test: 1e-5 Eh for CIS, 1e-4 Eh for TDA, 1 % for the strengths.
ORCA prints the energies to 1e-6 Eh. The test also checks density fitting
against the exact integrals and the inputs that are refused.
