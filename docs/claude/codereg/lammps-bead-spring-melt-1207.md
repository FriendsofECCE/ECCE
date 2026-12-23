---
type: map
title: "LAMMPS bead-spring melt: chains made in the generator, reduced values under their own keys, the launch stores them as the structure (#1207, #1202)"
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
- **The structure is the melt from the launch on** (#1202): `lammps.launchpp`
  turns the deck's data section into `ecce-structure.mvm` and
  `Launch::adoptMadeStructure` stores it, keeping the state (storing a structure
  resets it to "created"). Another code that makes its own structure can use the
  same file. The frames go to `BEADTRACE`, class NA, in sigma.
- Beads reach no code that does not say `SupportsBeads`: `DeckWriter::generate`,
  `MdTask::fragment`, NWChemMD's writer and `ai_common.check_beads` refuse, the
  last one also for a generator run by hand.
- The calculation still needs a structure, which the generator ignores.
- Checked: bond 0.97, pressure about 5, <R^2>/(N-1)b^2 between a free walk and
  the long-chain value.
