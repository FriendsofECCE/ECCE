---
type: pitfall
title: The docking examples' stored/ copy is a launched run; preparse.py must not touch it
area: codereg
paths:
  - data/client/examples/docking
  - tools/examples/preparse.py
  - tools/examples/redo_docking.py
  - tests/apps/examples_preparsed_test.py
issues: [1348, 1393]
---
For the Docking set `stored/<calc>/` is a copy of a real launched run (Inputs/
with vina.vinain and vina.vinafrag, Outputs/, Props/POSESCORE and GEOMTRACE,
launch_nodes = 1 in .ecce-meta), not a parse of the .out. The copy arm of
`examples_preparsed_test.py` asserts launch_nodes = 1. `preparse.py` refuses the
set; running it anyway, or following the "run preparse.py afterwards" advice of
`rerun_aminopyridine.py`, deletes Inputs/ and the launch metadata.

To change what a docking example shows (poses, search settings), run it through
the real Launch with `tools/examples/redo_docking.py run` and merge the result
with `install`. That rewrites the .out files, the run log, the Props, the run's
dates in .ecce-meta and `stored/stamp` (same FNV-1a as StoredCalcCopy::stampOf;
a wrong stamp makes the GUI re-parse silently and the run arm is lost).
The deck is the stored one with only num_modes/energy_range edited, so box and
seed (7) stay.

A run made on an offload host leaves that host in what ships, in three places
preparse's own patterns miss: the calculation and the job cache sit *beside*
ECCE_HOME (`<session root>/localdata/...`, `<session root>/tmp/ecce_...`), not
under it, so mapping the home prefix alone leaves halves like
`<ecce><rundir>`; the run log names the client host; and the .out names the
`ecce-pdbqt` the run was handed, which is a build tree. `install` neutralises
all three. After a regeneration, grep the set for `/home/`, the build host's
name and `<ecce>&lt;rundir&gt;` before committing.
