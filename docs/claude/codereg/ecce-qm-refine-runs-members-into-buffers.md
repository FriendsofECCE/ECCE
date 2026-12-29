---
type: map
title: "ECCE-QM refine_energy/refine_opt: each member is a full run into a buffer, only the lowest is kept (#1590)"
area: codereg
paths: [src/qm/main.cpp, src/qm/input.cpp, src/qm/input.hpp, tests/qm/refine_test.py, scripts/parsers/ecceqm.parse]
issues: [1590]
---
`main.cpp`'s `run_one` is the single-structure run every runtype uses;
`refine_ensemble` calls it once per member with `Input::runtype` already
`Energy` or `Optimize` (the parser sets `refine` and maps the two refine
runtypes onto them, so every existing check applies to a member unchanged).

- The text goes to a per-member buffer and `results.h5`, Molden and the orbital
  file to `<name>.member`; the member with the lowest energy so far renames
  them into place, the others delete them. The parser therefore reads one
  `energy_total` and one orbital set, the lowest member's. A job killed half way can
  leave a `.member` file behind.
- `begin conformer_table` and `begin conformer K relative_kcal X` come after
  that text, in ECCE-SE's layout plus a `source_rank` column. Anything that
  parses ECCE-SE's table by column count must allow the 7th column.
- A member fails on an exception, a non-zero return or two atoms closer than
  0.1 bohr (they would give an infinite repulsion, not an error): `refine_failed
  K reason`, skipped; all failing gives a non-zero exit.
- `refine_window` is measured on the members' `source_energy_kcal`, not on
  energies computed here; members outside it are neither run nor listed.
