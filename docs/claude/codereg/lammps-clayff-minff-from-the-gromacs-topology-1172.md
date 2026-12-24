---
type: map
title: "LAMMPS with ClayFF and MINFF: converted from the GROMACS topology minff_topology.py writes; atomipy types water hydrogens as hydroxyl (#1172)"
area: codereg
paths: ["scripts/parsers/lammps_topology.py", "scripts/parsers/ai.lammps", "scripts/minff_topology.py", "third_party/clayff/clayff.ff", "third_party/minff/min.ff", "tests/lammps/data_test.py", "tests/lammps/clay_test.py"]
issues: [1172, 1482]
---
`lammps_topology.assign` writes the structure as PDB, runs
`minff_topology.py build` (atomipy: types, charges, bonds, angles) and reads
`topol.top` with its includes and `#ifdef` blocks. No parameter is copied into
the pack, so a new atomipy or min.ff reaches LAMMPS as well.

- **Conversions**: GROMACS writes `k/2 (x-x0)^2`, LAMMPS `K (x-x0)^2`: halve.
  kJ to kcal / 4.184, nm to Angstrom, 1/nm^2 to 1/A^2 / 100. Morse (function 3)
  has the same form in both. Bond kinds in one system make `bond_style hybrid`.
- **atomipy gives water hydrogens the type `H` and the hydroxyl charge
  0.425** instead of ClayFF's `Hw`, 0.41: each water then carries +0.03 e and
  nothing complains. `Mineral` retypes a hydrogen bonded to `Ow`. The GROMACS
  Prepare adds water itself and does not meet this; `minff_topology.py build` on
  a structure that already has water does.
- **Water**: ECCE's ClayFF `min.itp` has no H-O-H angle and no Ow-Hw stretch;
  both are taken from `spc.itp`. MINFF with water is refused here, its water models
  are rigid. It runs through the theory Molecular from the GROMACS folder (`lammps_clay`: all seven
  models of `minff_topology.py`, every term and force).
- **min.ff's own water files**: tip3p-fb and tip4p-fb name atom types in another case than the type
  tables, and grompp refuses them; `copy_forcefield()` mends the copy. min.ff's own `opc.itp` has H-H 0.142461 nm in
  `[ settles ]`, an angle of 109.47 degrees, where OPC (and the file's own flexible angle) has 103.6, H-H 0.13712 nm.
  ECCE's two copies are corrected (#1497, `tests/minff/water_geometry_test.py` looks at every rigid water); Verify
  warns of a stored GROMACS (`gmx_check.py`) or LAMMPS (`lammps_check.py`) run with the old length.
- **Comparing a clay**: `periodic-molecules = yes`. The Coulomb sum of a mineral is 500 MJ/mol, and GROMACS'
  own value moves by 3 kJ/mol with `ewald-rtol`; look at the forces.
- **Exclusions**: LAMMPS has one `special_bonds` for the whole system.
  Without water only 1-2 pairs are left out (`0 1 1`, nrexcl 1). With ClayFF
  water 1-3 pairs too (`0 0 1`, nrexcl 2 of SPC); a hydroxyl has no 1-3 pair, as
  metal-oxygen is no bond.
- **MINFF angles are those of the structure** (each O-M-O at its own theta), so
  a mineral has as many angle types as distinct angles. When comparing with
  another program, build both topologies from the same rounded coordinates.
- **Charges are never zero by default.** Generic LJ needs a charge for every
  element or the word `none`. A mineral whose assigned charges are not a whole
  number within 0.02 e, or an oxygen with two hydrogens that is not typed as
  water, is refused.
- **Generic LJ** has charges per element and no bonds. Without a cell all pairs
  are in the Coulomb sum (`lj/cut/coul/cut`, a cutoff wider than the molecule).
- `lammps_data` compares every energy term with GROMACS on the same mineral
  (skipped without `gmx`), an ion pair with Coulomb's law and rock salt with
  its Madelung constant.
