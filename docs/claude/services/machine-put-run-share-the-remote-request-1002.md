---
type: map
title: "ecce-machine-put/run are ecce-remote with a machine name instead of a calculation (#1002)"
area: services
section: "Maps"
paths: ["src/apps/launch/ecce-remote.C", "src/comm/commxt/JobCatchUp.C", "src/apps/organizer/CalcMgr.C", "src/apps/organizer/CalcMgrApp.C", "tests/launch/ecce_remote_test.py"]
issues: [1002]
---
`ecce-machine-put` and `ecce-machine-run` are `ecce-remote` built twice
under another name (CMake `foreach`); the program reads `argv[0]`. With
`--machine` the request on `ecce_remote_request` carries `machine` (and
`mkdir`) instead of `url`; the Organizer answers it with
`JobCatchUp::remoteAction(calc = 0, ..., machine, mkdir)`, which shares the
put/run scripts with the calculation form. Differences: the login comes from
the user's `MachinePreferences` entry (`loginForMachine`, so only machines
registered in ECCE), the put directory is the last argument and is not
confined, `run` starts in the home directory, and there is no job-state check.
There is no per-machine connection log in the tree: every use goes into
`~/.ECCE/machine_remote.log` (the calculation form still writes the run log).
A `~` start in a directory is expanded by the machine's shell (`shdir`), the
rest is quoted.
