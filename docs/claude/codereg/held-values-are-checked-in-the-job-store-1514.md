---
type: map
title: "Held values are compared with the final structure in the job store, for every code"
area: codereg
section: "Input writers"
paths: [include/comm/HeldValues.H, src/comm/commxt/JobStore.C, scripts/ecce-check-props, scripts/ecce_si_export.py, tests/jobstore/testHeldValues.C, tests/launch/ecce_reparse_test.py]
issues: [1514]
---
`HeldValues.H` is the rule (no ECCE dependencies, tested with plain g++); `heldValuesCheck()` in
`JobStore.C` collects the data. A new code needs nothing: `ConstraintKinds` and
`ConstraintRuntypes` of its `.edml` say what it was given (`GeomConstraintUse`).
- The text goes into `runStatusReason` after any other warning, under the fixed line
  `Geometry Constraints not held:`. `HeldValues::without()`, `ecce-check-props` and `ecce_si_export.py`
  look for that line: change all of them together.
- `recordStatusReason()` does nothing in a re-parse; `heldValuesReparsed()` writes there, keeps the
  other warnings and replaces only its own lines. When the run cannot be judged it leaves the text alone.
- Fixed atoms are compared with the **first** GEOMTRACE table, not with the calculation's
  structure, which is the final one after an import (#874). A molecule may have been turned
  (standard orientation), so they are superposed; a structure in a cell is not, but its
  atoms may have been wrapped. A cell that changes takes its fixed atoms with it: not judged.
- Gaussian and MOPAC leave dummy atoms out of the table: rows are counted over the real atoms then,
  and a value on a dummy atom is not judged.
- An import (`Loaded`) is judged only if its output has the code's normal end
  (`HeldValues::endedNormally`); a code without a known last line is judged always.
