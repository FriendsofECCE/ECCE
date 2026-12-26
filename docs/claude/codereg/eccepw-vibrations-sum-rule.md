---
type: pitfall
title: "ECCE-PW vibrations: the grid error of the exchange-correlation energy sits in each atom's block with itself"
area: codereg
section: "ECCE-PW"
paths: ["src/pw/vibration.cpp", "src/pw/vibration.hpp", "src/pw/output.cpp", "tests/pw/run_tests.py", "tests/pw/vibration_test.cpp"]
issues: []
---
- An atom that moves alone moves past the points of the grid, and the exchange-correlation energy
  feels them. To first order this error is a sum over atoms, so it is in the diagonal 3x3 blocks only.
  `vibrations()` therefore takes these blocks from the others (acoustic sum rule) before the usual projection.
  With the projection alone NaCl at 60 Ry gives 177.6 cm-1, on a finer grid 164.0; with the rule 163.0 and 163.0.
- Spin and charge change nothing in this: both spin densities move with the atom, the background is not in the
  exchange-correlation energy, and the energy of a charged cell is unchanged when all atoms move together.
  Checked: OH- in a box, stretch on two grids 3733 and 3736 cm-1 (projection alone 3823 and 3757); bcc iron at 32 Ry 475.3 on
  the default grid and 473.6 on one of 48 points (projection alone 467.5 and 474.2).
- The curvature of the energy on a coarse grid has the error too: compare with it only at a cutoff where the grid matters little.
- The error of overlapping densities between two atoms is not removed; it is what is left of the grid dependence.
- The rotations of a single molecule in vacuum are projected out (`freeMolecule`, distances only: links up to 3 Angstrom,
  images at least 4.5 Angstrom apart). Librations in a molecular crystal are modes and stay.
