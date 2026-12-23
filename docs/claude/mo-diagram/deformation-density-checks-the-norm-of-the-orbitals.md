---
type: pitfall
title: "Orbitals read in another code's order of d and f look normal and integrate to the wrong number of electrons (#801)"
area: mo-diagram
section: "Densities on grids and planes"
paths: ["src/tdat/chemistry/DensityPlane.C", "src/tdat/chemistry/FreeAtoms.C", "src/tdat/chemistry/MoAoBasis.C", "tests/tdat/deformation_test.C"]
issues: [801, 475]
---
The basis functions of a stored calculation are put in order by the
registration of its code (`ecce:application`). An ORCA calculation whose
application was changed to ECCE-QM by hand, to read it without the code
pack, gave every d and f coefficient to another function: no message, a
plausible picture, and 76.27 electrons for TiF6(2-) (78) and 93.52 for
Cr(CO)6 (108). A calculation with `results.h5` (the ORCA benzene example)
hides it: that file names its own order.

- Never change the application of a fixture. Set `ECCE_PACK_DIRS` to the
  `test-packs` folder of a build (every ctest has it).
- Without the pack nothing is misread: `getResource()` gives no calculation,
  and one without an application is refused by `MoAoBasis::flatBasis()`.
- `Evaluator::integral()` is the analytic norm (sum over occupied orbitals of
  c.S.c) and takes milliseconds. `subtractFreeAtoms()` refuses when it is
  more than 0.05 off. The plain density, ELF and planes don't check. It cannot
  see functions exchanged on a single atom: they are orthonormal there.
- A box sum is no substitute: at 0.1 A a 3d core alone gives errors of
  0.01 electrons, at 0.15 A 0.07.
- The norm is also right with a core potential (38 of Ag(NH3)2(+)'s 66
  electrons); that is the other check, occupations against nuclei and charge.

The free atoms are unrestricted Hartree-Fock with open shells averaged. For
an atom whose ground state is spherical (N, Cr, Mn, Cu, Zn) the energy must
equal that of `ecce-qm` in the same basis to 1e-6 Eh; for others (Ti, C) it is
higher, that is the averaging. The radial grid has to start near 1e-7 bohr:
from 1e-5 the nuclear attraction inside the first point cost Cr 0.13 mEh.

In a `BasisSet.ecce_basisset` of type "element" there is one `<Group>` for each
element. A group for "Ag N H" gives no basis functions at all ("The stored
basis set does not match the orbital coefficients").
