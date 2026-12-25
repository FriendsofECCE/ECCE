---
type: pitfall
title: "0.33333 in a CIF hides symmetry from plane-wave programs; CifIO makes thirds and sixths exact (#1525)"
area: structures
paths:
  - src/tdat/chemistry/CifIO.C
  - src/pw/symmetry.cpp
  - scripts/parsers/ai.eccepw
  - scripts/parsers/ai.qe
  - tests/cifio/cif_symmetry_test.py
issues: [1525]
---
# Rounded fractions hide symmetry

ECCE-PW compares positions to 1e-5 bohr (`kSame`), Quantum ESPRESSO to about
1e-5 of the cell. LiTiS2 (COD 1529788) with S at 0.33333, 0.66667 gives both 4
operations instead of 12, and 277 k-points instead of 112 on a 12 x 12 x 7 grid.
Nothing fails; the run is only slower.

`exactFraction` in `CifIO.C` works on the text of the coordinate, because the
number of digits is the tolerance, and before the operations make the copies.
Loosening `kSame` instead would accept distortions that are real.

- A bracketed uncertainty means a refined value: it stays, also 0.33333(2).
- Fewer than three decimals (0.33, 0.17) stay: they say too little.
- The input writers were not at fault: 8 decimals in angstrom (`ai.eccepw`) and
  10 (`ai.qe`, `ai.cp2k`, `Fragment::dumpMVM`) are enough. Don't go below 7.
