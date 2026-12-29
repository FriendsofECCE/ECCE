---
type: pitfall
title: "ECCE-MD frames are stored unwrapped; the Geometry Trace wraps them for display (#1562)"
area: wx-viewer
paths: [src/viz/propsgcommands/GTStepCmd.C, src/apps/builder/GeomTracePropertyPanel.C]
issues: [1562]
---
- An ECCE-MD calculation is a plain calculation of runtype "Molecular Dynamics",
  not an `MdTask`; `GTStepCmd` wraps when the task is an `MdTask` **or** has that
  runtype, and the structure has a lattice.
- Wrapping is on the drawn fragment only. GEOMTRACE keeps the unwrapped path
  (MSD, diffusion read it); the `Unwrapped` parameter of `GTStepCmd` (toolbar
  **Show unwrapped**, `gtunwrapped on|off`) skips it.
- A new code's MD frames need the runtype or an `MdTask`, else they leave the box.
- Test: `tests/apps/md_trace_wrapped_test.py` (`gtinview` reports `outsidecell=`).
