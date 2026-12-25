---
type: pitfall
title: GFN2-xTB constants and conventions the paper leaves out
area: codereg
paths: [src/xtb/gfn2.cpp, src/xtb/d4.cpp, src/xtb/data.cpp, src/xtb/extract_data.py]
issues: [1520]
---
`src/xtb` follows doi 10.1021/acs.jctc.8b01176 (preprint 10.26434/chemrxiv.7246238,
whose SI prints all element parameters). Not in the text, or easy to get wrong:

- **Units of the parameter file**: GAM3, KCN* and LPAR* are ten times the paper's
  values, DPOL, QPOL and POLY* a hundred times. Levels are in eV, with
  1 hartree = 27.21138505 eV; the radii use 1 bohr = 0.52917726 angstrom.
- **N_val of Eq. 29** is not tabulated: 1 for H, F, Cl; 2 for O; 3 for C, N, P, S.
  The coordination number there is that of Eq. 18, although the text says D3.
- **Eq. 36** uses twice the tabulated hardness; the number of Gaussians in
  Eq. 35 is k(k+1)/2 for k references with the same rounded D3 coordination
  number, the free atom counting twice.
- **The three-body term** takes C6 with every atom at charge zero, not without
  the charge factor.
- **D4 reference data** are not in the GFN2 paper nor in an installed file:
  `extract_data.py` reads them from xtb 6.7.1's program (fixed addresses).
  Take the reference charges and the hydrogens' charges from the GFN2 set;
  the program holds several sets.

**Gradient.** xtb 6.7.1's own gradient differs from the differences of its own
energy by up to 2.5e-7 hartree/bohr (carbon in formaldehyde; about 4e-8 in
methane, 2e-8 in fluoromethane). `src/xtb` follows the energy there, so do not
tighten the 1e-6 of `tests/xtb/run_tests.py` below 1e-6 nor "correct" the terms
to match. `xtb-gradient-terms` checks each term against its own energy.
`src/xtb` is a separate LGPL program: no code from `src/qm`, nothing linked into
ECCE's libraries.
