---
type: rule
title: "CP2K hybrids: EPS_SCHWARZ 1.0E-6 is the default, from CP2K's own examples; CP2K itself has 1.0E-10 (#589)"
area: codereg
paths: ["scripts/parsers/ai.cp2k", "scripts/codereg/cp2ktheory.py", "scripts/codereg/cp2ktheory.dlg", "help/src/cp2k-hybrid.md"]
issues: [589]
---
`ES.Theory.GPW.EpsSchwarz` is 1.0E-6 in `ai.cp2k` and in both dialogs (keep the
three alike). Where the number comes from, read on 2026-12-26:

- CP2K's test inputs (`tests/QS/regtest-admm*`, `regtest-hybrid*`, `regtest-hfx*`,
  master f4cbfd7): 65 of 82 settings in inputs with ADMM are 1.0E-6; of those with a
  short-range potential 9 of 10, with a truncated one 7 of 15. Tests are made to be fast.
- The CP2K summer school 2018 (S. Ling, cp2k.org/events:2018_summer_school): the
  PBE0-TC-LRC and HSE06 examples have 1.0E-6. For "The Kohn Sham matrix is not 100%
  occupied" it advises a smaller value.
- cp2k.org/exercises:2017_uzh_cp2k-tutorial:hybrid: 1.0E-6 for 64 water molecules,
  with and without ADMM; typical values 1.0E-6 to 1.0E-9.
- The manual's ADMM page and input reference give no value for a purpose; the
  keyword's own default is 1.0E-10. CP2K's larger PBE0 benchmark has 1.0E-8.

So 1.0E-6 is the usual start, at the loose end, not a proven accuracy: ECCE has no
comparison of its own (1.0E-7 against 1.0E-6 for diamond did not finish).
