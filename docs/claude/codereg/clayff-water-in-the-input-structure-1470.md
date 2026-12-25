---
type: pitfall
title: "Water already in a ClayFF input structure stays inside MIN, so min.itp must carry SPC's types, bonds, angle and exclusion (#1470)"
area: codereg
paths: [scripts/minff_topology.py, tests/clayff/run_tests.py, third_party/python/atomipy/forcefield.py, third_party/python/atomipy/write_top.py]
issues: [1470, 930]
---
- atomipy types a water oxygen `Ow` but its hydrogens `H` (hydroxyl), unless
  the residue is named SOL. `clayff_retype` makes them `Hw`.
- The water is not split off: atom order and count of `conf.gro` are the
  input's (the LAMMPS set-up relies on that). `clayff_itp` therefore writes the
  terms of `clayff.ff/spc.itp` for it: O-H bonds and H-O-H angle with their
  numbers, `[ settles ]` under `RIGID_WATER`, and the H-H exclusion, which
  MIN's `nrexcl 1` does not give.
- **A reader of min.itp must not add the water angle again**; take it from
  `[ angles ]` or from spc.itp, not both.
- atomipy's `write_itp` wrote every angle one atom off when the first atom was
  a water oxygen (`ecce_minerals.py` does not, #1167). The M-O-H angles are
  made from the neighbour lists, duplicates kept (a cell one unit wide bonds an
  oxygen to two images of one metal).
- **MINFF** has no terms for water inside MIN (`Ow` is not in min.ff): grompp
  refuses it, and `build` and `system` warn. `system` ("From the Builder") splits
  water by residue name; `Fragment::dumpGRO` names it HOH.
- The Prepare window reaches the ClayFF case only through a cell file that
  holds water ("From the Builder" is MINFF only).
