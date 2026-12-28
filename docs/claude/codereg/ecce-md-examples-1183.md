---
type: checklist
title: "ECCE-MD class examples: made in src/md/examples, shipped as imports in General Chemistry (#1183)"
area: codereg
paths: ["src/md/examples", "src/apps/organizer/CalcMgr.C", "tools/examples/preparse.py", "data/client/examples/genchem"]
issues: [1183, 1181]
---
`src/md/examples/<name>/` has `eccemd.mdin` (from `ai.eccemd`; ctest `eccemd_examples`
compares), `about.txt` (what to look at in class) and `results/` (from `make_examples.py`;
the speeds and displacements are of the 81 production frames of 101, the trajectory is
thinned). The seven are shipped in Gases, liquids and solids as `eccemd-<name>`, stored by
an import: `<name>.mdout` and `.mdin`, `ecce-parse-md.txt`, and `ecce-parse-traj.txt`,
which is the input, a line `ECCE-TRAJ` and the frames of `results/eccemd.gro`.
After a new run, make these again and run `preparse.py genchem`.

- The Organizer finds an example's output by the extension list in `collectExamples`
  (`.mdout`, `.epwout` since 9.8; keep it equal to `EXTENSIONS` in `preparse.py`), else only
  through a current `stored/stamp` and `stored/<calc>/`. Without `.mdout` listed a new
  example, which has no stored copy yet, was never imported and `preparse.py` could not store it.

Each run has a minimisation and an equilibration of a quarter of its steps. The numbers in
`about.txt` and in help `ecce-md.md` are means of `--seeds 8`; "+-" is the standard
deviation of one run, not the error of the mean. Water averaged 296.8 K at 298 K set over the printed rows of 8
runs: too few rows. Over every step of 16 runs it is 297.69 K; the random numbers of those
seeds alone predict -0.40 K, so the thermostat has no bias (its sum of squares was checked
over 3 million draws). With 2 fs steps the centres of rigid water run at 298.8 K and the
rotation at 296.6 K, with 1 fs at 297.9 and 297.5 K: an effect of the time step.

**Displacement of a gas**: `mdanalysis` follows atoms through the box by the nearest
image from frame to frame. With frames 20 ps apart in an 8 nm box, D of neon came out ten
times too small, without a warning. Since #1485 ecce-md writes the crossings into
eccemd.gro and mdanalysis warns for files without them:
[md-speed-and-msd-come-from-the-mdanalysis-program.md](md-speed-and-msd-come-from-the-mdanalysis-program.md).
