---
type: checklist
title: "ECCE-MD class examples are in src/md/examples until the code is offered; how to move them (#1183)"
area: codereg
paths: ["src/md/examples", "src/apps/organizer/CalcMgr.C", "tools/examples/preparse.py", "data/client/examples/genchem"]
issues: [1183, 1181]
---
`data/client` is installed as a whole, so an example there shows a hidden code to
every user. `src/md/examples/<name>/` has `eccemd.mdin` (from `ai.eccemd`;
ctest `eccemd_examples` compares), `about.txt` and `results/` (from
`make_examples.py`; the speeds and displacements are of the 81 production frames of 101,
the trajectory is thinned). It is not a stored calculation.

Each run has a minimisation and an equilibration of a quarter of its steps. The numbers in
`about.txt` and in help `ecce-md.md` are means of `--seeds 8`; "+-" is the standard
deviation of one run, not the error of the mean. Water averaged 296.8 K at 298 K set
(1.6 K from run to run, so 0.6 K for the mean): not explained, chance is not ruled out.

To move them into General Chemistry once ECCE-MD is offered:
- There is no `eccemd.expt`, so an output cannot be imported: `stored/` must be a copy of a
  launched run, as for Docking; `redo_docking.py` is the model (launch harness,
  host names out, stamp). `preparse.py` must refuse these too.
- `CalcMgr.C`: `.mdout` in the list of output extensions, a note per example in `kNotes`,
  `kExampleSetVersion`; the counts in `examples_test.py`, `examples_preparsed_test.py`.
- `make_examples.py --thin Outputs/eccemd.gro` after the launch, not before the
  job's analysis.

**Displacement of a gas**: `mdanalysis` follows atoms through the box by the nearest
image from frame to frame. With frames 20 ps apart in an 8 nm box, D of neon came out ten
times too small, without a warning. Since #1485 ecce-md writes the crossings into
eccemd.gro and mdanalysis warns for files without them:
[md-speed-and-msd-come-from-the-mdanalysis-program.md](md-speed-and-msd-come-from-the-mdanalysis-program.md).
