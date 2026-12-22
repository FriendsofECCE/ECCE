---
type: map
title: "LAMMPS bead-spring melt: chains made in the generator, reduced values under their own keys, beads not shown (#1207, needs #1202)"
area: codereg
paths: ["scripts/parsers/lammps_beads.py", "scripts/parsers/ai.lammps", "scripts/parsers/lammps.thermo", "data/client/config/properties", "tests/lammps/beads_test.py"]
issues: [1207, 1202]
---
- Theory `FF/KremerGrest`: `lammps_beads.py` makes the chains (random walks,
  bond 0.97) and the deck pushes them apart with a growing soft potential before
  the run. `reset_timestep 0` and a two-column thermo style keep the push out of
  the results: `lammps.desc` reads rows of fifteen numbers.
- **Reduced numbers never get a physical unit.** With `units lj` the thermo row
  goes to `LJTEVEC`, `LJPEVEC`, `LJTEMPVEC`, `LJPRESSVEC`, `LJDENSVEC` (unit
  class NA, "reduced LJ units" in the name). `TEVEC`, `TEMPVEC` or `MDPEVEC`
  would be labelled kJ/mol or K by the MD Summary panel. The Progress box plots
  no temperature either, because it labels one K. A new view of an MD run must
  not assume the physical keys.
- **The beads are not shown.** What is missing for that (#1202): an atom kind
  that is no element (name, radius, colour, mass), a structure whose length unit
  is not Angstrom (measurements, scale and `GEOMTRACE` all say Angstrom), and
  bonds longer than a covalent one. The dump is kept in the run directory; its
  frames have no `element` column, which makes `lammps.geomtrace` skip them.
- The calculation still needs a structure, which the generator ignores.
- Checked: bond 0.97, pressure about 5, <R^2>/(N-1)b^2 between a free walk and
  the long-chain value.
