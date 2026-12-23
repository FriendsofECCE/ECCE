---
type: pitfall
title: "MD energies and frames are written at different intervals: pair them by time (FRAMETIME), never by number (#1181)"
area: codereg
paths: ["include/tdat/FrameTimes.H", "src/tdat/chemistry/ResultsFromCalc.C", "src/apps/builder/GeomTracePropertyPanel.C", "src/apps/builder/StepPlotAxes.H", "scripts/gensub", "scripts/parsers/gromacs.geomtrace", "scripts/parsers/lammps.geomtrace", "scripts/parsers/lammps_job.py", "scripts/parsers/eccemd.geomtrace", "tests/md/frame_times_test.py"]
issues: [1181]
---
- TIMEVEC has the times of the energy rows. The frames are thinned by the job
  script (every k-th and the last), so even equal counts do not mean equal times.
- FRAMETIME (ps) has one value per GEOMTRACE frame. GROMACS: the PDB TITLE of
  `trjconv`; ECCE-MD: the title line of the frame; LAMMPS: dump step times the
  time step, only for one constant step in real or metal units.
- A minimisation has no FRAMETIME. The ML-potential and xTB runs print a time
  with every frame, so there TIMEVEC is the frames' time and nothing changes.
- results.h5: `/trace/md` gets the frame times, and energies only when every
  frame has a table row at its time; `/series` holds the whole table.
- Results stored before this have no FRAMETIME and keep the old pairing (by
  equal count, or by position along the run in Geometry Trace).
