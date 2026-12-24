---
type: map
title: "FRAMEBONDS: a run in which bonds form and break brings the bonds of each frame (#1177)"
area: wx-viewer
paths: [src/viz/propsgcommands/GTStepCmd.C, src/apps/builder/GeomTracePropertyPanel.C, scripts/parsers/lammps.geomtrace, scripts/parsers/lammps_bonds.py, scripts/parsers/lammps_job.py]
issues: [1177]
---
- One table per GEOMTRACE frame, rows of two atom numbers from 1. A
  PropTSVecTable has one number of rows for all frames, so rows of zeros fill up.
  The number must not depend on later frames: the live parser prints only what is new.
- **"Fold into lattice" is on by default and ends in `addCovalentBonds`**, so with a
  cell it replaces any bonds set before it. `processStep` skips it for FRAMEBONDS;
  the parser puts whole molecules into the cell instead.
- Unwrapped coordinates (xu) of single atoms do not keep a new molecule together:
  its atoms may come from different images. The parser joins them by nearest images.
- ECCE's distance rule is for structures at rest. In hydrogen burning at 3500 K it
  gives LAMMPS' molecules in few frames; radii + 0.5 Angstrom does in 86 of 101.
- The panel asks for FRAMEBONDS once per number of frames: a property that is not
  stored is looked for on the disk at every call.
