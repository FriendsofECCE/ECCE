---
type: map
title: "ECCE-SE's solvent: ECCE-QM's CPCM cavity around GFN2's charges, dipoles and quadrupoles"
area: codereg
section: "New-code checklist (gotchas found integrating ORCA, issue #38)"
paths: ["src/qm/cavity.cpp", "src/qm/cavity.hpp", "src/qm/solvent.cpp", "src/xtb/solvent.cpp", "src/xtb/model.hpp", "scripts/codereg/eccesetheory.dlg", "scripts/parsers/eccese_check.py", "tests/xtb/solvent_test.cpp"]
issues: []
---
`src/qm/cavity.*` (library `eccegeom`, no integrals) is shared by ecce-qm and
ecce-se; `src/qm/solvent.*` keeps only the coupling to a basis set. In ecce-se
the atomic moments of Eqs. 20 and 25, undamped, give the potential at the surface
points; the reaction potential is added to dE/dx in `Model::evaluate`, so the Fock
matrix and the overlap part of the gradient need nothing else.

- Moments are kept because they are GFN2's own electrostatics: against 17 neutral
  molecules the mean absolute deviation is 1.9 kcal/mol with them and 2.5 with
  atomic charges only. Bromobenzene is the exception (-5.8 against -1.2).
- 50 points on carbon and other spheres equally dense (`even_points`). Caffeine:
  2 kJ/mol from the converged surface, 0.2 kJ/mol spread on rotation; 110 points
  0.9 and 0.1, but three times the time. Lebedev sizes 74, 230 and 266 have
  negative weights and cannot be used for a surface.
- The surface matrix is factorised once for each geometry; that is the cost.
- Radii: ECCE-QM gained Rb, Sr, In-Ba and Tl-Rn (Mantina 2009) with this. The d and
  f block are refused by the program and by the Input Checker (`NO_CAVITY`).
- `solvation_energy` is q.V/2 (`EPCM`), not E(solvent) - E(gas).
