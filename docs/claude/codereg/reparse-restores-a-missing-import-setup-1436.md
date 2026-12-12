---
type: pitfall
title: "Re-Parse restores an imported calculation's missing theory and basis (#1436)"
area: codereg
paths: [src/comm/commxt/JobCatchUp.C, scripts/parsers/ORCA.expt, tests/apps/reparse_outputs_test.py]
issues: [1436, 898]
---
Re-Parse Outputs runs the property parsers only. An output imported before
the import script could read its setup (ORCA -3c composites before #898)
kept no theory and no basis set, and the Viewer then says "this calc does not
have a valid basis set" for every orbital view. Such calculations are not
always shipped examples (a copy of a retired example set, say), so the
example top-up cannot replace them.
- `JobCatchUp::reparse`, for a Loaded calculation with no theory, or with no
  basis set although the theory needs one, runs the code's `CalcImport` script
  on the stored output in `<stage>/setup` and calls `TaskJob::import` there.
- `import` resets the run state and dates; they are saved and put back.
- A launched calculation is never touched: it has the setup it ran with.
