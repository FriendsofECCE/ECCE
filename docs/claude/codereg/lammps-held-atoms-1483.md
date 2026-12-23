---
type: pitfall
title: "LAMMPS: atoms held fixed need their own integrator group, temperature and a cell that does not change"
area: codereg
section: "Input writers"
paths: ["scripts/parsers/ai.lammps", "scripts/parsers/ai_common.py", "data/client/cap/LAMMPS.edml", "tests/lammps/held_test.py"]
issues: [1483]
---
`ai.lammps` reads the Builder's fixed atoms (from 0) from the `-c` file and writes the groups
`ecce_held` and `ecce_moving`. Silent errors if a part is missing:
- `fix setforce 0 0 0` alone holds the atoms in a minimisation; in dynamics the integrator must
  also leave them out, or a thermostat rescales whatever velocity they have.
- `compute temp` on `all` counts the held atoms' degrees of freedom: the table is then too cold.
  The table (`thermo_modify temp`) and the thermostat (`fix_modify integrate temp`) both use
  `ecce_temp`, on the moving atoms, with `extra/dof 0`: the held atoms take up momentum, so the
  centre of mass is not at rest. `thermo_modify` must come after `thermo_style`, which resets it.
- `fix npt`, `fix deform` and `box/relax` move the held atoms with the cell (`dilate all`), or
  strain them against their periodic images if they are left out (`dilate`): refused.
