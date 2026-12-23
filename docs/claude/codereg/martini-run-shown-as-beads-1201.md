---
type: map
title: "A GROMACS Martini run is stored and shown as beads: gmx_beads.py, the ECCE-BEADS mark, MdTask's .beads file (#1201)"
area: codereg
paths: ["scripts/parsers/gmx_beads.py", "scripts/parsers/gromacs.launchpp", "scripts/parsers/gromacs.geomtrace", "src/dsm/edsiimpl/MdTask.C", "tests/martini/beads_view_test.py"]
issues: [1201]
---
- `gmx_beads.py` reads `topol.top` and `conf.gro`; a system is beads when every
  mass is 0, 36, 45, 54 or 72, else it returns None and nothing changes. Radius
  is sigma/2 of the self interaction (nm to Angstrom), colour by type letters.
- `gromacs.launchpp` writes `ecce-structure.mvm` and puts `; ECCE-BEADS` in the
  .mdp; gensub then writes X frames and `gromacs.geomtrace` makes BEADTRACE.
- `MdTask::fragment` stores a bead structure as chemsys.mvm text named
  `<input molecule>.beads` (configuration, no PDB: a PDB loses the bead radius
  and type). `getTaskFragment` reads it before everything else and, if the
  output PDB exists with the same atom count, takes its coordinates and makes
  the molecules whole. An atom structure stored later removes the file, so an
  all-atom run never sees a stale one and takes its old path unchanged.
- `getTaskFragmentSummary` still reads PDB files (atoms named by bead).
