---
type: map
title: "ECCE-MD beads: units lj, chain and scatter, one term for pairs and FENE bonds (#1519)"
area: codereg
paths: ["src/md/beads.hpp", "src/md/beads.cpp", "src/md/input.hpp", "src/md/input.cpp", "src/md/output.cpp", "tests/md/bead_tests.py"]
issues: [1519]
---
- Input: `model kremer-grest`, `chain polymer bead 16`, `scatter polymer 32`,
  `box density 0.85`; every keyword is listed in `src/md/input.hpp`. `units lj`
  (the model brings it) must come before anything with a unit: it sets defaults.
- **Reduced numbers carry no physical unit.** `System::kb`, `bar` and
  `density_unit` are 1 then, and `output.cpp` replaces the unit words of its
  formats. New code must use these members, not the constants of `units.hpp`.
  A reader that looks for "kJ/mol" finds "epsilon"; ECCE's own does not read a
  run of beads yet.
- `BeadTerm` adds the repulsion of bonded pairs with the bond, and the list
  leaves them out (`exclude 1`), as LAMMPS does with `special_bonds fene`. So
  "bonds" in the output holds only the FENE part, "lj" all repulsion.
- The random start goes through a soft repulsion growing to 60 (`push_steps`,
  not part of the steps of the run). Pushing amplifies the last bits: runs with
  different numbers of threads part ways there. Compare from a restart file.
- With `thermostat langevin` the centre of mass is not held: `removed_dof` is 0.
- `spring` is a bond that does not exclude its pair, and `attraction` the cosine
  well; `model cooke-lipid` uses both and agrees with LAMMPS to 1e-11 (`md_beads`).
- 320 of those lipids from `scatter` in a box of 14 sigma: one flat bilayer across
  the box after 300 to 400 tau (order of the lipids along its normal 0.75, as in a
  bilayer laid by hand). A sheet that has to span the box needs about 1.2 sigma^2
  per lipid and side.
