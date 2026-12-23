---
type: map
title: "Stages of an MD run: described once in md_stages.py; how the LAMMPS results tell them apart (#1483)"
area: codereg
paths: ["scripts/parsers/md_stages.py", "scripts/parsers/ai.lammps", "scripts/parsers/lammps_job.py", "scripts/parsers/lammps.desc", "tests/lammps/stages_test.py"]
issues: [1483]
---
- `md_stages.read(ai, prefix)` gives the stages (minimisation, heating,
  equilibration, production) from settings with any code's prefix; the ai.*
  only writes them. GROMACS and ECCE-MD do not use it yet.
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
  trajectory at for mdanalysis. MD Summary averages everything: it has
  no property that says where production starts.
- A row at a stage border is printed twice (end of one, start of the next).
- "Stopping criterion = max iterations" fails the job only if no `run` follows.
