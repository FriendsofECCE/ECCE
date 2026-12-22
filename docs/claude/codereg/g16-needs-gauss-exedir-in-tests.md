---
type: pitfall
title: "g16 started without GAUSS_EXEDIR crashes before it reads the deck; a test must set it itself"
area: codereg
paths: [tests/verify/run_tests.py, tests/launch/g16_guess_test.py, tests/basisload/named_basis_check.py, tests/qm/charges_test.py, tests/tddft/run_tests.py, scripts/gensub]
issues: []
---
- `/path/g16 < deck` with no `GAUSS_EXEDIR` prints "No executable for file
  l1.exe" and ends with a segmentation fault (status 139). `g16root` alone does
  not help. It works from a shell whose login profile sets the variable and
  fails over a non-login ssh, so a test passes on one computer only.
- The job script is not affected: gensub's `gaussianScript` puts the folder of
  the registered program into `GAUSS_EXEDIR`, after a value that is already set.
- A test that runs g16 directly sets `GAUSS_EXEDIR` to the folder of the g16 it
  found. "Entering Link 1" in the output is the sign that the deck was read;
  without it `tests/verify` counts the deck as not run.
