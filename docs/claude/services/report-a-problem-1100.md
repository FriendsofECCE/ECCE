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
  only one on Windows). Change both; `tests/reportproblem/masking.txt` runs
  through both and also lists lines that must stay readable. Test the script
  on macOS too: its sed stops at bytes that are not UTF-8 without `LC_ALL=C`,
  and its awk needs minutes for a regular expression on a line of megabytes.
- `timeout` puts its command into a process group of its own, so ending the
  script's group does not end every writer. Masking therefore replaces a file
  by a new one instead of writing into it.
- On a full disk `fwrite` succeeds and only the flush or close fails; without
  checking that, an empty file counts as written. `RLIMIT_FSIZE` 0 shows it in
  a test.
