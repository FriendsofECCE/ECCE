---
type: map
title: "Stages of an MD run: described once in md_stages.py; how the LAMMPS results tell them apart (#1483)"
area: codereg
paths: ["scripts/parsers/md_stages.py", "scripts/parsers/ai.lammps", "scripts/parsers/lammps_job.py", "scripts/parsers/lammps.desc", "scripts/parsers/lammps.prodstart", "src/apps/builder/MdAverage.H", "tests/lammps/stages_test.py"]
issues: [1483]
---
- `md_stages.read(ai, prefix)` gives the stages (minimisation, heating,
  equilibration, production) from settings with any code's prefix; the ai.*
  only writes them. ECCE-MD uses it too; GROMACS not yet.
- **The minimisation comes before the dump and prints 5 columns, not 15.**
  LAMMPS counts its iterations as time steps and prints 0 K: in the usual table
  they would be stored as dynamics. `reset_timestep 0 time 0.0` then starts the
  clock; the job script knows that line and keeps the frame times.
- **`run N upto`** makes N the last step of the stage, so Progress and the table
  count alike.
- **A continued run** reads `lammps.continue` before the styles, and the deck
  repeats the bond and angle coefficients: a new `bond_style` forgets those of the
  restart file. Frame times take their offset from the log's first table row.
- `# ecce-stage production from step N` is what the job script cuts the
  trajectory at for mdanalysis; heating and equilibration say `before step N`.
- **Averages start at `MDPRODSTART` (ps)**, for any code: MD Summary
  (`src/apps/builder/MdAverage.H`) then ignores the code's own whole-run `MD...AVG`.
  In a `.desc`, `Remember=average_from` starts the Progress box's `Average=` over.
- **`Remember=heat Value=-` at `minimize` hid the temperature of the dynamics after
  it**; the Progress entry leaves out rows of exactly 0 K instead.
- **A shear needs `change_box all triclinic` before the `dump`**, or LAMMPS stops; with the lengths free,
  `fix npt` needs `scalexy no scalexz no scaleyz no`, or it also scales the tilt `fix deform` sets.
- **Position restraints** are up to four `fix spring/self` of equal strength, all defined at the start and removed one
  by one: a spring defined later would hold the atoms where they are by then. They need `fix_modify energy yes` for a
  minimisation, and `fix constraints` (SHAKE) must be defined again after them, as the last force.
- **GPUs**: only `lmp -h` (`package API` lines) tells KOKKOS from the GPU package; the job script asks it.
- **Own input lines** (`OwnLines`, `;` between them) stand between
  `# ecce-own-lines begin/end`, after the velocities. `run`, `timestep` and the
  like are refused: the job script counts them to put a time on the frames.
- A row at a stage border is printed twice (end of one, start of the next).
- "Stopping criterion = max iterations" fails the job only if no `run` follows.
