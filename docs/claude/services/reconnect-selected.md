---
type: map
title: Organizer Reconnect Selected runs the single-job reconnect per eligible calculation
area: services
paths: [src/comm/commxt/JobStore.C, tests/launch/reconnect_race_test.py, include/comm/ReconnectRules.H, src/comm/commxt/JobCatchUp.C, src/apps/organizer/ReconnectSelected.C, src/apps/organizer/CalcMgr.C, tests/progress/reconnect_rules_test.C, tests/launch/reconnect_selected_test.py]
issues: [601, 599, 684, 689]
---
Run Mgmt > Reconnect Selected... (also the calculation context menu and the
multi-select Run Mgmt menu) takes the same selection as Launch Selected
(`CalcMgr::launchSelection()`: the project table's rows when several, else the
tree item). A selected project is not expanded; its table rows are.

Eligibility is `ReconnectRules::problem()` (wx-free, plain values in), and it
is the only rule: Run Mgmt > Reconnect Job Monitoring, Reconnect Selected,
the tree's and the project table's context menus (`reconnectProblem()` in
CalcMgr.C) and `reconnectJob()` itself all ask it. Submitted, Running,
Waiting, Incomplete (Unsuccessful), Monitor Error and System Error qualify,
only with a machine registered here, a job id and a run directory. Completed
and Killed do not: a reconnect deletes the stored outputs first, and Killed
means a user's cancel. Everything else is listed and skipped with the reason.
`JobCatchUp::plan()` fills the values from the calculation.

**Pitfall (#689): menus that pick their own states diverge.** The context
menus once enabled the item for Submitted/Running/Waiting, Run Mgmt followed
the XML `reconnectJob` states, and the batch skipped Incomplete as "already
finished". The XML now only decides where the item appears; the unit test
checks that every `reconnectJob` task lists all the states the rule accepts.
The table's one-row menu reaches the batch items through `launchSelection()`
(the tree selection is then the project). Hook: `tablecontextmenu URL...`.

Each eligible row runs `JobCatchUp::reconnect()` -- the call behind the
single Reconnect -- on the GUI thread, one after the other, rows of one
machine together. A non-Waiting row first gets `ecce_ejs_kill`, as the single
path does. The Organizer opens its own login in `Launch::validateRemoteLogin`
for each job; with `ECCE_SSH_CONTROL_DIR` the first one makes the master and
the later ones reuse it, and the job stores that `startJobStore` spawns meet
on the per-host lock (#599, owned-ssh-master.md). Without an owned master
(libssh, Windows) the later jobs rely on AuthCache having the password.

Hooks: `reconnectselectedlist URL...` (what the dialog shows, `;`-joined
`name|machine|state|ok or reason`), `reconnectselectedshot PNG URL...`,
`reconnectselected URL...`.

**Pitfall: the old store must not touch the remote on `ecce_ejs_kill`
(#601).** The per-host login lock (and the ssh master behind it) is per
session, so a store left over from an earlier session logs in again by its
own means when it runs remote commands, and its cleanup's `rm -f
eccejobmonitor eccejobmonitor.conf ...` can land in the middle of the new
store's copy of those files. On `ecce_ejs_kill` a store therefore only closes
its own stream (`gKilledLocally` in `JobStore.C`): no Ctrl-C, no remote `rm`,
no state change and no `WaitingJobs::remove` (the new store owns them). The
old monitor ends on SIGPIPE at its next write.

Both Reconnect paths then wait in `CalcMgr::stopOldMonitor` (at most 15 s,
100 ms steps) until `WaitingJobs::watched(url)` is false -- the old
`eccejobmaster` holds that flock for its store's life -- and start nothing on
timeout ("previous monitor still running"). A Waiting row is stopped and
waited for too when its lock is held: eccejobmaster keeps the lock while it
restarts a store that parked with exit 4 (#684: skipping it started a second
monitor per job). `JobCatchUp::reconnect` itself refuses while the job is
watched. Reconnect Selected and the catch-up call `forgetMasterAttempts()`
once per run (`reconnect(..., forget=false)`), so one Cancel is not followed
by a dialog per job.

A monitor FATAL before the store has seen any job status (missing or
half-copied configuration, Init errors) goes to `restartSystem()`: the job is
parked as Waiting (exit 4), never Failed. FATALs after the first status keep
`restart()`.

Hooks: `reconnectjob URL` (the single Reconnect; answers `reconnected: ...`,
`failed: ...` or `previous monitor still running`);
`ECCE_TEST_EJS_KILL_DELAY_MS` delays the old store's exit. Test:
`tests/launch/reconnect_race_test.py`.

**Stored results go last.** `JobCatchUp::reconnect()` logs in, checks the run
folder (`Launch::runFolderHolds`: it is there, and still has a main output
that ECCE holds) and copies the monitor files before it deletes properties
and outputs, right before `startJobStore`. A folder cleaned up by the cluster
therefore costs nothing; an ended job then keeps its state, an active one
waits. The main output is looked for under every name it can have on the host
(`OutputCopyCheck::hostNames`: suffix mapping, batch number). A submitted,
running or waiting job without any is reconnected, and the stored results stay
until its files replace them. Test: `tests/launch/reconnect_keeps_results_test.py`.

**One reconnect at a time.** `WaitingJobs::watched()` is true only once the new
`eccejobmaster` runs; the login and the copy before it take seconds, and two
windows (or the session start and a Reconnect) both passed the check and
started a monitor each. `JobCatchUp::reconnect` holds `WaitingJobs::Claim` from
its first check until the master has its lock. `eccejobmaster` itself still goes
on without the lock: a folder that cannot be locked must not stop a launch.

**Whose files a run folder holds.** The launch leaves two hidden files there:
`.ecce.job`, empty until the job store writes the job's id into it, and
`.ecce.before`, a list of the folder before the job. `runFolderHolds` refuses
another job's id and says it can't tell when there is none (a folder of an
older ECCE); the store never writes the id into a folder without the file, or
a Reconnect would claim a later job's folder. A file that is unchanged in the
list (inode, size, full time) is still stored: ECCE can't know that it is
unwanted. The run log and `runStatusReason` name it as maybe old
(`noteEarlier`), the state stays; finished umbrella windows (`wNN_*`) are not
named. Don't turn this into leaving files out: a failed second launch lists
the first job's results too.
