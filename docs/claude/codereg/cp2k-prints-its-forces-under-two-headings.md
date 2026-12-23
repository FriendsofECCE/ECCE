---
type: pitfall
title: "CP2K prints forces under two headings: 'FORCES| Atomic forces' (new) and 'ATOMIC FORCES in [a.u.]' (2023.1 and earlier)"
area: codereg
section: "Pitfalls"
paths: ["scripts/parsers/cp2k.desc", "scripts/parsers/cp2k.egradvec"]
issues: [783]
---
Both blocks are in hartree/bohr and feed one `[EGRADVEC]` entry (the monitor takes one
entry per key): the Begin and End lines are alternations, and `cp2k.egradvec` reads either
row shape. The old rows are `atom kind element x y z` with no `FORCES|` prefix and end at
`SUM OF ATOMIC FORCES`. The fixture `tests/parsers/fixtures/cp2k/old_forces_2023_1.cp2kout`
is built after CP2K's printed format, not taken from a real run; replace it when a real
2023.1 output turns up. Test: `tests/parsers/cp2k_old_forces_test.py`.

The layout of the old block was compared with `write_forces` in `src/force_env_utils.F`
of CP2K 2023.1 (2026-12-23): same headings and columns.
