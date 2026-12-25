---
type: pitfall
title: "Report a Problem: macOS runs ecce-diagnose with bash 3.2, and everything in the archive is masked"
area: services
paths: ["packaging/ecce-diagnose", "src/wxgui/ewxClasses/ewxReportProblem.C", "src/util/genutil/SecretMask.C", "packaging/ecce_report.py", "tests/reportproblem"]
issues: [1100, 1099, 143]
---
- `/bin/bash` on macOS is 3.2. Inside `$( )` it takes the `)` of a case label
  as the end of the substitution: write `(label)`, not `label)`. The script
  runs up to that line, so its output looks complete until one reads the end.
  `tests/reportproblem/diagnose_test.py` looks for this on every system.
- The masking rules exist twice: `packaging/ecce_report.py`, for `ecce-diagnose`
  and `ecce --bug`, and `SecretMask`, over every file before it is zipped. Change both; `tests/reportproblem/masking.txt` runs
  through both and also lists lines that must stay readable. The rules in
  `_MORE` are only in Python: everything in the archive has been through it.
- A rule such as `[\w.+-]+@` without a lookbehind for the same characters takes
  minutes on one long word (base64 in a log). `names_test.py` times such lines.
- `/a/b.C` in a stack trace must not teach the name `b`: it is the class name.
- Names (#143) are taken out by `ecce_report.py` only. It reads all files
  first: a calculation's name is known from a path in one log and is a bare
  word in the next. A word such as `error` or `state` can be the name of a
  calculation too; those to keep readable are in `COMMON`.
- `timeout` puts its command into a process group of its own, so ending the
  script's group does not end every writer. Masking therefore replaces a file
  by a new one instead of writing into it.
- On a full disk `fwrite` succeeds and only the flush or close fails; without
  checking that, an empty file counts as written. `RLIMIT_FSIZE` 0 shows it in
  a test.
