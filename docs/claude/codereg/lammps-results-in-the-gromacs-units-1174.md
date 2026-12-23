---
type: map
title: "LAMMPS results: the GROMACS keys and units, the unit style kept in a side file, a thinned dump with whole molecules (#1174, #1175)"
area: codereg
paths: ["scripts/parsers/lammps.desc", "scripts/parsers/lammps.thermo", "scripts/parsers/lammps.geomtrace", "scripts/parsers/lammps_units.py", "scripts/parsers/lammps_job.py", "tests/lammps/results_test.py"]
issues: [1174, 1175]
---
- **Keys and units are those of `gromacs.energy`** (kJ/mol, bar, K, ps, nm^3,
  kg/m^3), so MD Summary, the step plots and results.h5 need nothing for LAMMPS.
  The panel writes nm^3, kg/m^3 and kJ/mol/nm (`FMAX`) as fixed labels, whatever
  unit the property has: the parser must convert.
- **A thermo row does not name its units.** A parser script gets one line, so
  `lammps.units` keeps the `units` line in the job store's folder
  (`lammpsUnits`, as `orca.energy` does with `orcaIrcE`). A style without
  factors stops the script: no property rather than a wrong unit.
- **A minimisation prints Temp and KinEng 0**; they are not stored, or the
  panel would call it a dynamics run.
- **Trajectory.** The job keeps `lammps.lammpstrj` in the run directory and
  writes at most 101 frames (every n-th and the last) to `ecce-parse-traj.txt`,
  read with a `File=` entry when the run ends. The dump has unwrapped
  coordinates; `lammps.geomtrace` brings a molecule that has left the box by
  more than a quarter back whole. The first frame is the calculation's
  structure. A tilted box's BOX BOUNDS are those of its bounding box.
- A dump counts steps: the job script puts the time step (ps) first, and
  `lammps.geomtrace` makes FRAMETIME of it (md-frames-have-their-own-times-1181).
- **Progress**: steps and temperature. Energy and pressure are not drawn: the
  box labels them kJ/mol and bar, and a `[PROGRESS]` pattern cannot convert.
- Not live: the trajectory comes at the end of the run.
