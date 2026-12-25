---
type: pitfall
title: "GROMACS Prepare: \"has water\" is not \"is solvated\"; crystal waters are kept and the box is filled round them"
area: codereg
paths: ["scripts/gensub", "tests/gromacs_md/crystal_water_test.py"]
issues: [1118]
---
- One water in a protein file once switched off `gmx solvate`. With ions to add genion mostly
  stopped; a neutral protein at 0 mol/L, or one with some hundred waters, passed with a box at
  0.01 to 0.5 g/mL. Later tasks do not say so.
- **A box in step1.gro proves nothing:** without CRYST1 pdb2gmx writes the extent of the atoms.
  A compact protein fills that to about 1 g/mL, so the density alone does not decide either.
  The rule asks for both: density at least 0.8 g/mL, and water at 0.6 g/mL or more in the volume
  the rest leaves free. Small boxes from `gmx solvate` are only 0.89 g/mL, and lipids take more
  room than the 0.74 mL/g assumed: do not raise the limits without the cases of the test.
- `PRESOLV` is 0 from there on for a file with crystal waters; `KEPT` holds their number.
- genion picks waters from the group SOL at random, the file's too. `added.ndx` has a group SOL
  with the added ones only; `genion -n` still finds the molecule type by that name. The kept
  waters then count as solute for `-rmin`.
- Only `SOURCE=protein`; a mineral, a box of molecules and a built system have their own rules.
- A droplet in vacuum cannot be told from crystal waters, so its box is filled.
- TIP3 is not a water to pdb2gmx: the task stops, with every force field.
