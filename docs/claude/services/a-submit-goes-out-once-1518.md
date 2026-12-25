---
type: rule
title: "A submit goes out once; what proves that it did not arrive (#1518)"
area: services
section: "Pitfalls"
paths: ["include/comm/Transport.H", "src/comm/rcommand/Transport.C", "src/comm/rcommand/OpenSshTransport.C", "src/comm/rcommand/SshTransport.C", "src/comm/rcommand/RCommand.C", "src/comm/commxt/Launch.C", "siteconfig/QueueManagers", "tests/launch/testSubmitOnce.C", "tests/launch/testLaunchSessions.C"]
issues: [1518, 1504, 887]
---
The transports repeat a command after ssh's 255 (new login, next master). A
job submission must not be repeated, so it is sent with `Transport::Once`
(`RCommand::execOnce`, `execbg`, every `spawnDetached`):

- `exit 0` goes first, with the usual repeats, logins and overflow masters. Only
  if it works does the submit follow, one time. That costs one ssh session per
  job. If it fails, nothing was sent and the calculation is not marked.
- **Never decide from stderr that a command did not run.** A login shell's
  banner can hold ssh's own words ("Permission denied (").
- 255 is ssh's status and also the script's, so under `Once` it is always
  `TransportResult::lost`, whether or not the master is alive.
- `Once` is an argument and `lost` part of the result, not state of the
  transport. Each `Launch` makes its own `RCommand` and transport
  (`adoptConnection` is used for reconnecting only); separate programs share
  the master on disk, not the object.
- A detached process answers with `ECCE-PID <n>` on its own line. Numbers a
  login shell prints are not taken; no such line means it may be running.

After a lost submit `Launch::findQueuedJob` takes a job only when exactly one
row has a number of the queue's form (`jobIdParseExpression`) and the run
directory, and every other row can be read. "Not in the queue" needs two
complete answers (exit status 0) 5 s apart and none of `.ecce.status`, output
and parse file in the run directory; the launch cleared the old ones. Anything
else sets `:submituncertain`. LSF's `bjobs -J` exits 255 when it finds no job,
so on LSF such a job is always marked.

The libssh client does not open an ended login again: the test before the
submit fails and the launch stops with nothing sent.

The reader of `siteconfig/QueueManagers` drops the space at the end of a
`jobIdParseLeadingText`. A form behind such a text starts with `[ ]*`, or no
number is found and every submit fails (`ecce_launch_move` tests Slurm's).
