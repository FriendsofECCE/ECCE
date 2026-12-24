---
type: map
title: Organizer Launch Selected submits through LaunchBatch, not the Launcher window
area: services
paths: [include/comm/LaunchBatch.H, src/comm/commxt/LaunchBatch.C, src/apps/organizer/LaunchSelected.C, tests/launch/launch_selected_test.py]
issues: [492, 516, 1504]
---
`LaunchBatch` is the wx-free copy of what `WxLauncher::saveJob/buildArgs`
do from a calculation's stored `launch_*` values; keep it in step with them.
A launch check (`Launch::launchWarning`) only appears while staging, so the
summary dialog shows static checks (machine registered, queue, cores, wall
time) and a check's text goes into the result list after the submit; the
batch never stops for it. Steps run on a worker thread as in
`WxLauncher::runLaunchStep`, so `CalcMgr::getAuthorization` forwards a login
to the GUI thread. Test hook: `launchselected URL...`.

Which calculations: `CalcMgr::launchSelection()` takes the project table's
rows when more than one is selected, because the Run Mgmt menu can fire while
`p_focusOnTree` still points at the tree and `getSelection()` then answers
with the single tree item. A wall time is required only where a queue manager
takes one (`LaunchBatch::wallTimeRequired`); a direct "Shell" machine such as
localhost is registered with Q:TL but passes no limit. Hook:
`launchselectionrows URL...`.

A failed submit (Launcher or batch) stays Ready, but `LaunchBatch::recordFailure`
stores the message in `runStatusReason` and appends it to the run log
(`TaskJob::appendJobLogCreating`, which starts the log when the calculation
has never run); `clearFailure` removes the reason after a successful submit.
The Organizer status line shows the reason for Ready calculations too.

Launch on: the summary's "Launch on:" choice (and `on=MACHINE`,
`profile=NAME` before the URLs in the hooks) makes `LaunchBatch::plan` carry
each calculation's settings over (`carryOver`): cores, nodes, memory and wall
time cut to the machine's and queue's limits, a queue the machine lacks
becomes its default. A Shell-manager machine lists no queues, so nothing is
cut or replaced there. `storeTarget` writes the changed settings just before
the submit, so a submit that then fails (or a staged machine) still leaves
them stored. `launchjob launchdata URL` prints them.

Non-blocking (#640): the interactive batch is `LaunchSelected::Batch`, a
wxTimer-driven state machine (one `tick()` per 30 ms, one worker thread per
submit step, no nested Yield) owned by `CalcMgr::p_batch`. While it exists
`refuseDuringBatch` blocks Delete/Cut/Paste/drag, Run Mgmt tasks and a second
Launch Selected, and `confirmAndQuit` refuses to quit. Broker messages stay
deferred until it ends. The hooks `launchselected` stay synchronous
(`LaunchSelected::run`); `launchselectedasync URL...` and `launchselectedstatus`
leave the batch running for the test.

`Target` also carries `queue` and `wall` (`ecce-launch queue= wall=`); they
work without `on=` (carryOver then keeps the stored machine). `Plan::notes`
collects what was filled in or dropped (no stored queue replaced by the default,
no stored wall time, a machine without TL that drops `#SBATCH --time`). Notes
warn only; `ecce-launch` prints them as `name: note: ...` (`warn` lines from
`CalcMgr::launchForCommand`) and the dialog appends them to Changed.
`CalcMgr::findNodeFresh` re-reads from the nearest ancestor the tree has, so a
whole study copied in after the load is found (#721).

Speed (#1504): over OpenSSH every `RCommand::exec`, `exists`, `directory`, `cd`
is a session of its own (round trips plus the start of the user's shell on the
login node), so a launch step sends one script, not a row of small commands.
`transportCopy` sends several files as one tar stream (`OpenSshTransport::putAll`,
fallback: two sessions a file). What is about the machine and not the job goes
through `Launch::hostCheck`, answered once per batch (`Batch::p_hostChecks`);
only an answer is kept, a failure is asked again. Anything about one job's
folder or input must not go there. `ecce-launch` gets a `progress` reply per
calculation, which restarts its ten-minute wait; `done` repeats all the lines.
