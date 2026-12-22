---
type: map
title: "LAMMPS: a one-file deck with the atoms after quit, settings in fixed units, a pack only (#1171, #1173)"
area: codereg
paths: ["packs/LAMMPS/pack.txt", "data/client/cap/LAMMPS.edml", "scripts/parsers/ai.lammps", "scripts/parsers/lammps_data.py", "scripts/parsers/lammps_job.py", "scripts/parsers/lammps_check.py", "scripts/codereg/lammpstheory.py", "scripts/codereg/lammpsruntype.py", "tests/lammps/runs_test.py", "scripts/parsers/lammps_reaxff.py"]
issues: [1030, 1171, 1173]
---
- **The deck is one file.** LAMMPS reads atoms only from a data file, so that
  file follows the `quit` line between `# ecce-data begin` and `# ecce-data end`,
  where LAMMPS never reads. `lammps_job.py` cuts it out as `lammps.data` in the
  run directory; run a deck by hand the same way.
- **`quit` leaves no "Total wall time" line.** The normal end is the echoed
  `quit` in the log. A minimisation out of steps also ends normally and exits
  0; its "Stopping criterion = max iterations" makes the job Unsuccessful.
- **Dialog values have one fixed unit** (kcal/mol, Angstrom, fs, K, bar);
  `lammps_data.UNITS` converts to the unit style of the deck (`real`: atm and
  fs; `metal`: eV, ps, bar). Another unit style needs its row there.
- **The cell**: LAMMPS wants a along x and b in the xy plane. `Box` turns other
  cells, atoms included, and the deck says so; the results are then in the
  turned frame. A left-handed cell is refused.
- **No cell** gives `boundary m m m` with a margin of the cutoff + 2 A: with a
  tight box LAMMPS stops ("box size << cutoff").
- **`fire` cannot relax the cell** (LAMMPS: box/relax works with cg and sd).
- **Never fill in a parameter.** An element without Lennard-Jones parameters
  is an error that names it.
- The Calculation Editor shows the button in its
  first group, since a code it does not know goes there (`CalcEd.C`).
- Tests: `lammps_input` (goldens and refusals), `lammps_runs` (real runs against
  a direct lattice sum, energy conservation, thermostat and barostat means),
  `packs_lammps`, and with the option ON `launch_lammps` and `apps_packs_missing`.
- **ReaxFF** (#1177): an element can be listed in a force field file without any
  bond parameters (S in `ffield.reax.lg`); LAMMPS runs it and the atom never
  bonds, so `lammps_reaxff.read` does not count it as covered. The time step has its
  own key, or 1 fs would stay from another theory. The Viewer must draw the bonds
  of each frame from its distances (covalent radii, nearest image in a cell),
  not from the structure; not done.
