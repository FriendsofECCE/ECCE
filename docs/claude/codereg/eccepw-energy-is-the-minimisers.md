---
type: pitfall
title: "ECCE-PW: a relaxation fails when the forces are not the exact slope of the energy"
area: codereg
section: "ECCE-PW engine"
paths: ["src/pw/forces.cpp", "src/pw/relax.cpp", "src/pw/scf.cpp", "src/pw/basis.hpp", "tests/pw/relax_test.cpp"]
issues: [1544]
---
The minimiser compares energies to about 1e-10 Hartree. Small corrections that are
harmless for a printed result then end a run in refused steps:
- The net force of the FFT grid may be taken off the atoms only when none is held
  fixed (`forces(..., held)`): with one held, the others do move against the grid.
- Every band with charge belongs in the density. A limit on the occupation loses
  electrons that the Fermi level has counted.
- Plane waves of nearly equal length must not share one value (`onShells`).
Check a new term with differences of the total energy, atoms held and not.

The total energy after a relaxation of the cell belongs to its own set of plane
waves. At a low cutoff it changes by 3e-8 Hartree for 1e-8 bohr of the lattice, so
compare two runs by the energy with the constant set (`constantSet`).
