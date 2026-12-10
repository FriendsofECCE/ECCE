---
type: pitfall
title: "Import tests wait for the job store's end, not a settle time (#1364)"
area: services
paths: [src/apps/organizer/CalcMgr.C, tests/apps/apps.py, tests/apps/mopac_import_modes_test.py, tests/apps/calcimport_test.py, tests/apps/summary_test.py]
issues: [1364, 1426, 1046]
---
With `ECCE_TEST_CALCIMPORT` + `ECCE_TEST_IMPORTREPORT` the Organizer imports,
waits for the eccejobmaster job store to end (state Loaded or a failed
state), prints `ECCE_TEST_IMPORTREPORT: store ended|still running after N s`
and its report lines, then `_exit`s. That exit is the completion signal.

`apps.run(..., settle=S)` SIGTERMs the app's whole process group after S
seconds; the store is started with `nohup` in that group. On a busy host the
Organizer's part of the import (window, the 2 s hook timer, the setup parse
scripts, Launch's checks) alone outlasted a 20 s settle, so the Organizer and
any store it had started died before anything was stored, and the test read
"stored nothing" -- which looks like a lost import but was not: left to exit
by itself, every import completed under the same load (raman, 12 busy loops
on 4 CPUs; the store's own part then took 4-9 s). `settle` for these runs
must be an upper bound above the hook's own 600 s wait, never an estimate.

`getState()` is `(RUNSTATE)-1` before the store writes a state; with the
enum's unsigned type a plain `< STATE_LOADED` reads that as ended, so the
hook compares as int.
