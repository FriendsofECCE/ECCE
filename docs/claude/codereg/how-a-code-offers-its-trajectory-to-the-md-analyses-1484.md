---
type: map
title: "How a code offers its trajectory to the shared MD analyses: <code>.mdsystem and a description script; which GROMACS analyses still call gmx (#1484)"
area: codereg
paths: ["include/util/MdSystem.H", "src/util/mdanalysis", "src/apps/mdanalysis/mdanalysis.C", "scripts/ecce_gmxanalysis.py", "scripts/parsers/lammps.mdsystem", "scripts/parsers/lammps_mdsystem.py", "scripts/parsers/lammps_job.py", "scripts/parsers/ai.lammps", "tests/lammps/analysis_test.py"]
issues: [1484, 1181, 1030]
---
Analyses are written once, in `src/util/mdanalysis`. They need four things of a
run: open and next frame (`MdTrajectoryReader`), masses, groups.

- **What a code brings** (all files in its pack, matched by its `parsers` line):
  - `scripts/parsers/<code>.mdsystem`: name of the trajectory and input, the
    analyses offered, the name of the script. `ecce-gmxanalysis` finds a run by it.
  - the script, which prints `ecce-mdsystem 1` from the input: factors to nm, ps
    and nm/ps, ps per step, temperature, and a line per atom (id, type, element,
    mass, molecule number and name). The format is in `MdSystem.H`.
- **C++ reads the same file** (`MdAnalysisRun::offer`): Launch fetches the
  `trajectory` under the size limit, JobStore stores it and runs `mdanalysis`
  here if the host had none, the MD Analysis panel lists `analyses`, the Speed
  panel shows `novelocities`. ECCE-MD has one with `reader --eccemd` instead of
  a script. A second `filesToTransfer` line would replace the first.
- `mdanalysis --system FILE --traj FILE` takes it for speeds, displacement,
  `--rdf` and `--profile`. Only a new trajectory *format* needs C++: a
  `next...()` in `MdTrajectory.C`, told from the start of the file.
- **Group numbers count atoms in order of id**, and so do the lines of the
  description. Speeds and displacement need whole molecules and use
  `MdSource::order` when the ids of a molecule are apart; groups must not.
- **`MdFrame::unwrapped`** (xu, xsu, or image flags): no nearest-image step, or a
  fast atom or a chain longer than half a box is folded back. From wrapped
  coordinates in a box that changes, the displacement is approximate (0.7 % for
  a box that varies by 1 %).
- **Tilted box**: BOX BOUNDS are those of the box around it. A profile is taken
  along the fraction of the box vector, over the height of the cell: a Cartesian
  y depends on which image of the atom is stored. For z, and any rectangular
  box, this is what it was.
- **Reduced units** have factors 1 and names of their own (σ, τ). `mdanalysis`
  writes no `ecce-parse-md.txt` for them: the panels label m/s and nm^2.
- Two types with one label get "-2" etc.; an atom of no molecule is one by
  itself, named by its type, so a mineral gives a displacement per type.
- ECCE's LAMMPS dynamics decks save velocities, with 8 decimals: 5 are too few
  for Angstrom/fs. The bead melt does not.

**Still gmx for GROMACS runs** (`do_*` in `ecce_gmxanalysis.py`): `rdf`, `density`,
`energy`, `rms`, `gyrate`; `rmsf` and `hbond` use gmx only for whole molecules
and the topology. Next to move: `rdf` and `density`, whose shared functions
exist (left out: `--surf`, the charge density); then `gyrate` and `rms`, small
functions that need whole molecules, which would give them to LAMMPS too.
`energy` reads GROMACS' binary .edr; LAMMPS needs its thermo rows instead.
