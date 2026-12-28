---
type: pitfall
title: "Gaussian 16 counterpoise with NBO stops in l607: the input leaves NBO out"
area: codereg
paths: ["scripts/parsers/ai.gauss16", "scripts/parsers/verifyinput", "scripts/codereg/ged16runtype.dlg", "scripts/codereg/ged16runtype.py", "tests/parsers/ai_fragment_guess_test.py", "tests/verify/run_tests.py"]
issues: [1574, 1091]
---
- `Counterpoise=N` runs the population analysis on every fragment as well, and
  NBO stops with "Error in SR CORTBL" (l607) on the first fragment with ghost
  atoms; the job is Unsuccessful. A calculation copied from one with NBO keeps
  `UseNBO`, so `ai.gauss16` drops NBO whenever `cp_fragments` is set and prints
  `ai.gauss16 note [Counterpoise=]` (Verify shows it as "?").
- The Theory dialog cannot see the Runtype dialog's tick, so the NBO box is not
  greyed; the note sits under *Counterpoise correction* instead.
- `verifyinput` used to call such a deck BAD twice: `O(Fragment=1)` was not an
  atom and `0 1 0 1 0 1` was not a charge line. Both are Gaussian's syntax; the
  checker now reports `fragments` and, for NBO on a counterpoise route, UNSURE
  `counterpoise`.
