---
type: pitfall
title: "Report a Problem: macOS runs ecce-diagnose with bash 3.2, and everything in the archive is masked"
area: services
paths: ["packaging/ecce-diagnose", "src/wxgui/ewxClasses/ewxReportProblem.C", "src/util/genutil/SecretMask.C", "tests/reportproblem"]
issues: [1100, 1099]
---
- `/bin/bash` on macOS is 3.2. Inside `$( )` it takes the `)` of a case label
  as the end of the substitution: write `(label)`, not `label)`. The script
  runs up to that line, so its output looks complete until one reads the end.
  `tests/reportproblem/diagnose_test.py` looks for this on every system.
- The masking rules exist twice: `mask()` in the script, for people who run it
  by themselves, and `SecretMask`, over every file before it is zipped (the
  only one on Windows). Change both.
- On a full disk `fwrite` succeeds and only the flush or close fails; without
  checking that, an empty file counts as written. `RLIMIT_FSIZE` 0 shows it in
  a test.
