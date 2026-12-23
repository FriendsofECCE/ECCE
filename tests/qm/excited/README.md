# Excited states of ECCE-QM against ORCA

`excited_test.py ECCE_QM_EXE [--table]` (ctest `qm_excited`) runs the
calculations of `cases.py`, singlets and triplets, and compares them with
`oracle.json`, ORCA 6.1.1's numbers. `gen_oracle.py ORCA_EXE WORK_DIR` made that
file from the decks in `orca/`.

Settings that make the two comparable: no resolution of the identity (`NORI`),
all electrons excited (`NoFrozenCore`; ORCA freezes the core otherwise), VWN5 in B3LYP and in the LDA (`LSD`), fixed
geometries. The grids are each program's own: ORCA's DEFGRID3, ECCE-QM's
default for the SCF and 50 x 194 for the kernel (wB97X: below).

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
| water CAM-B3LYP | 5 | 3.3e-5 | 0.01 % |
| formaldehyde CAM-B3LYP | 5 | 2.0e-5 | 0.03 % |
| formaldehyde CAM-B3LYP, full | 5 | 1.9e-5 | 0.12 % |
| butadiene CAM-B3LYP | 4 | 5.0e-6 | 0.00 % |
| NH2 UCAM-B3LYP | 5 | 1.0e-5 | 0.01 % |
| formaldehyde wB97X | 5 | 8.3e-6 | 0.12 % |

"Full" is `excited_method full`. The states of the radicals are
unrestricted, and <S^2> agrees within 1e-4. Butadiene in TD-HF has an imaginary triplet
root, in ORCA too; the test checks that this is said.

**wB97X** needs a finer grid for its kernel than the other functionals, in both
programs. Largest change of a state of formaldehyde against converged grids:

| kernel grid | largest change, Eh |
|---|---|
| ECCE-QM 50 x 194 | 2.8e-4 |
| ECCE-QM 75 x 302 | 7.1e-5 |
| ECCE-QM 60 x 434 (used for wB97X) | 4e-6 |
| ORCA, own TDDFT grid (194 directions, also with DEFGRID3) | 2.3e-4 |
| ORCA, `GridXC 7`, `IntAccXC 6.0` in `%tddft` (used for `oracle.json`) | 8e-6, from the SCF grid |

With both grids converged the programs agree to 4e-6 Eh. ORCA's own wB97X and the
one from libxc give the same states within 1e-6 Eh.

A check without another program: the sum of f / E^2 over all states of
`excited_method full` is the static polarizability, and the SCF in a field gives
it without the kernel. LC-wPBE, water: 5.0349 both ways (2e-6 relative). wB97X,
formaldehyde: 13.0525 and 13.0524 (6e-6 relative; 2.3e-4 on the 50 x 194 grid).
Limit 1e-4.

Limits of the test: 1e-5 Eh for HF, 5e-5 Eh for DFT, 1 % for the strengths.
ORCA prints the energies to 1e-6 Eh. The test also checks density fitting
against the exact integrals and the inputs that are refused.
