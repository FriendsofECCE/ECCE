---
type: map
title: "The calculation summary shows the allocation and how much is left (#613)"
area: services
section: "Design"
paths: ["tests/launch/allocations_ssh_test.py", "src/apps/organizer/AllocationsDialog.C", "include/dsm/AllocationLeft.H", "tests/machregister/testAllocationLeft.C", "src/apps/builder/CalcInfoPanel.C", "src/apps/organizer/CalculationContextPanel.C", "include/comm/AllocationQuery.H", "src/comm/rcommand/AllocationQuery.C", "src/tdat/resources/RefMachine.C", "src/tdat/resources/RefQueueMgr.C", "siteconfig/QueueManagers", "src/apps/machbrowser/MachineBrowser.C", "src/comm/rcommand/OpenSshTransport.C", "src/comm/rcommand/RCommand.C", "include/dsm/MachinePreferences.H", "include/dsm/AllocationProfiles.H"]
issues: [613, 541, 487, 599, 1226]
---
**Status: built after review.** The maintainer approved the one remote-shell
change (`RCommand::execOnLiveLogin`, over `OpenSshTransport::loginIsLive()`).

The "Launch Info" block of the calculation summary (`CalcInfoPanel`, Machine,
Queue, # Processors, Run Directory, Start Date ...) gets two lines for a
machine that has an allocation command: **Allocation:** (the account the job
was submitted with) and **Left:** (core-hours used of allocated, "checked
10:20").

## What exists already
- The command is already a machine setting: `RefMachine::allocationCommand()`
  (Register Machines, Connection tab, "Allocation command"), with the queue
  manager's default behind it (`Slurm|queryAllocationCommand: sshare -l -U -u
  $USER` in `siteconfig/QueueManagers`), resolved by
  `RefQueueManager::allocationCommand(qmgr, machineCommand)`. The Machine
  Browser's Allocation button runs it and shows the raw text.
  **No new setting is needed**: #613's "set per machine in Register Machines"
  is this field. Empty (and no queue-manager default) means the lines are not
  shown. A workstation uses no queue-manager default, as in the Browser.
- The account is stored per calculation at launch since #541
  (`launch_account`, `launch_profile`; `Launchdata::account`, `profile`).
  A calculation launched before that falls back to its profile's account (Default if none).
- Per profile? The command is per machine; only the account differs per
  profile. The command gets the account through a `##account_no##`
  substitution (same token as the submit script), so `projinfo -p
  ##account_no##` works. A command without the token is run as written and its
  whole output is the raw fallback (below). Slurm default for a stored account:
  `sshare -n -P -A ##account_no## -o Account,User,RawUsage,GrpTRESMins` is
  not the default today (the default is the per-user fair-share view); adding
  a second, account-keyed default `queryAllocationLeftCommand` is a separate
  decision, see "Open".

## Remote shell
- **Which connection.** `RCommand` on the machine's registered shell, user
  and front end, exactly as `MachineBrowser::queryStatus` builds it, with
  `execout(cmd, out, "", timeout=20)`. Under `ECCE_SSH_CONTROL_DIR`
  (`owned-ssh-master.md`) that is a session on the shared master.
- **No new login, except Refresh (#1226).** The summary must not be what opens a login. Before
  running, ask the transport whether a master is live
  (`OpenSshTransport::masterAlive()`, `ssh -O check`, a local socket test);
  if not, show the cached value or nothing, and run nothing. This needs one
  small public method (`RCommand::loginIsLive()`, false for any transport that
  cannot tell, including libssh and Windows) -- the only change in
  `src/comm/rcommand`. The command is never run with a password, never
  through `openMaster()` and never starts askpass, so it cannot cause a
  dialog or count against the `.outcome` memory of `owned-ssh-master.md`.
- **Off the GUI thread**, like the launch steps (`launch-steps-run-off-the-gui-
  thread.md`): the panel is drawn at once from the cache and refreshed with
  `CallAfter` when the command returns. A MaxSessions refusal is not retried.
- **Never on a machine without the command**, and not for `localhost` /
  `noRemoteAccess` / `dummy` machines (no connection exists), nor for a
  calculation with no stored account.
- **Central server.** Preferences, cache and the command are per user on the
  client; the data server is not involved and nothing is stored in the
  calculation. A shared system broker (SharedBroker) changes nothing: the
  command runs from the user's own session.

## Caching
- Key: machine + account. Value: parsed result, raw text, time read. In memory
  of the program showing the summary, plus a small file
  `~/.ECCE/AllocationCache` (one line per key) so a restart inside 15 minutes
  does not ask again. Read at most every 15 minutes per key; shared by every
  summary that names the same machine and account. A failed run is cached too
  (as "nothing", 15 minutes) so a down cluster is not tried on every click.
- Shown with its time ("checked 10:20"); an old cache entry is shown, marked
  with its time, only while the master is not live.

## Parsing
Parsing rules go in wx-free code (`include/dsm/AllocationLeft.H`, header-only
like `AllocationProfiles.H`) with a unit test from recorded samples; the panel
only shows the result.
- **projinfo (HPC2N/NAISS).** Real output (anonymised copy in
  `tests/machregister/fixtures/projinfo-kebnekaise.txt`): one block per
  project, `Information for project <account>:`, then `Allocations:` with
  lines like `kebnekaise:  30000 CPUhours/month, used 7.4% the past 30 days`
  (a monthly rate and a percentage of the past 30 days, not used/allocated
  totals), one line per resource (CPU, GPU), then `Usage on ...` per calendar
  month. Shown as `7.4 % of 30 000 CPU-h/month used (past 30 days)`, GPU
  allocations appended compactly. The block is found by the account (any
  case); with one CPU line that line is taken, with several the machine's
  resource name would be needed (not configurable yet: shown as the heading
  line instead).
- **Slurm `sshare`/`sreport`.** No verified sample, so no numbers are
  computed from them: the raw-line rule below applies.
- **Anything else** (a site's own tool, a column layout not recognised, no
  matching row, a number that does not parse): show the one output line that
  contains the account, trimmed to 120 characters, with the time; if no line
  contains it, show nothing. Wrong numbers are worse than the raw line, so a
  rule that finds a pair that is not used <= allocated plus a margin falls back
  to the raw line too.

## Where it shows and when it shows nothing
- `CalcInfoPanel` Launch Info, under Queue: "Allocation: naiss-2" always when
  an account is stored and the machine has the command; "Left: 12 000 of
  50 000 core-h (checked 10:20)" when a value or a raw line exists.
- Nothing, with no error text, when: no command; no stored account; no live
  connection and no cache; the command failed, timed out (20 s) or printed
  nothing; the output matched no rule and has no line with the account. The
  reason goes to the log only.

## Built
- `include/dsm/AllocationLeft.H` (parsing, 15-minute cache, tested by
  `profiles_test.py` with `testAllocationLeft.C`).
- `RCommand::execOnLiveLogin` runs the command through an `OpenSshTransport`
  with no askpass and no password, and only if `loginIsLive()` (`ssh -O check`)
  says a shared connection is open; false for libssh, local machines and
  failures. A master that dies between the check and the run just fails.
- `CalcInfoPanel` shows Allocation (the stored account) and Left, reads in a
  background thread, caches in `~/.ECCE/AllocationCache` (also failures, for
  15 minutes), and refreshes itself when the answer lands.
- Not tested: the live path against a real or stubbed ssh master, and the panel.
- Open: a resource-name setting for projects with several CPU allocations; an
  account-keyed Slurm default command.

## Where the code lives (moved 2026-10-27)
- The read (account fallback, 15-minute cache, background thread, live
  connection only) is `AllocationQuery` in `src/comm/rcommand` (wx-free, in
  `eccercmd`, which both apps link). `onDone` runs on the query's thread and
  only counts; the window looks at the count from a timer.
- Shown in the Organizer's calculation summary (`CalculationContextPanel`,
  Launcher block, two rows under Comp. Date, `refreshAllocation`) and in the
  Viewer's `CalcInfoPanel`.
- A calculation with no stored `launch_account` (launched before #541) uses
  the account of its profile, or of Default when none is stored.

## Moved to Tools > Allocations (2026-10-28)
The "Left" row was removed from both calculation summaries: it read as what
the job used, and an unrecognised command showed a raw output line. The
usage per account is now a window, Tools > Allocations
(`src/apps/organizer/AllocationsDialog.C`): one row per machine and profile
account (`AllocationQuery::targets()`), read with `AllocationQuery::check`
(same cache, live login only, `force` for Refresh). Unrecognised output shows
"not recognised" with the raw line as the row's tooltip; the cache text holds
both (`AllocationLeft::encode`/`decode`). For Slurm's default command
`AllocationQuery` substitutes `AllocationLeft::slurmCommand()`
(`sshare -n -P -A ##account_no## -o Account,User,RawUsage`); the Machine
Browser keeps `sshare -l -U -u $USER`. Test hook: `allocations` in the
`ECCE_TEST_ORGANIZER` commands prints `ALLOC: machine|account|used|checked`.

## "Remaining on submission" removed (#737, 2026-11-01)
The summary row, the submit-time snapshot (`launch_allocleft`,
`TaskJob::allocationSnapshot`, `AllocationQuery::snapshotBegin/snapshot`) and
the Launch.C calls are gone: the value had no timestamp and was missing for
some jobs. Tools > Allocations (live, with the time read) is the one place for
the allocation left. Old stored calculations still carry `launch_allocleft`;
it stays in `StoredCalcCopy`'s kSkip and the examples_preparsed volatile
list, and nothing reads it.

## launch_account is read from the generated script (#871)
The launcher's account field can be empty while the machine's CONFIG block
or a queue default puts `#SBATCH --account=...` (or `#PBS -A`, `#BSUB -P`) in
the header. `Launch::generateJobSubmissionFile` therefore reads the account
back from the script after gensub (`SubmitHeaderCheck::submitAccount`) and
stores it in `launch_account`, for the GUI launch and `ecce-launch` alike (both
run `Launch`). A script with no account directive leaves the stored value
alone. `launch_allocleft` stays unwritten (see above): ECCE has no number at
submit time and adds no query there.

## Refresh logs in (#1226)
The one exception to "no new login": **Refresh** in Tools > Allocations
(`AllocationQuery::check` with `force`). When `execOnLiveLogin` finds no live
login, the background thread builds an `RCommand` from the registry, as
Launch and the terminal do: key or agent, the password cache under
`ECCE_SSH_CONTROL_DIR`, else `ecce-askpass`; no new auth mechanism. A new
OpenSSH master stays open for later reads. Logins are serialised per host
(`gHostLogin`), so two accounts on one cluster log in once. Opening the
window, the summaries and every non-forced read still never log in. The
reason a check did not run (`Result::why`) is shown: `not checked: <why>` with
no answer, `<used> (old; <why>)` and `<time> (old)` over an older one.
Test: `tests/launch/allocations_ssh_test.sh` (test sshd, a key host and a
refused-key host, `allocations` then `allocations refresh`).
