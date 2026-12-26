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

The submit's session first writes the queue's jobs of this name to
`.ecce.queued` in the run directory, behind a random word, so an old list is
never taken for this one. It is no session or round trip of its own. After a
lost submit `Launch::findQueuedJob` decides:

- **Taken as ours**: exactly one row with a number of the queue's form
  (`jobIdParseExpression`) and the run directory that is not in the list nor
  the calculation's last number; the list is complete, every row can be read.
- **"Not in the queue"**: two complete answers (exit status 0) 5 s apart with
  no job of that name at all, and none of `.ecce.status`, output and parse file
  in the run directory (the launch cleared the old ones).
- **Not clear** (`:submituncertain`, with number and directory; the next launch
  warns): everything else. Also an older job, a job whose directory reads
  differently (it may be ours under another view of the path), no complete
  list, and a script whose `-J`/`--job-name` line gives another name.

LSF's `bjobs -J` exits 255 when it finds no job, so on LSF such a job is always
marked.
Its list before the submit counts as an answer when the text names the job
("Job <name> is not found"), as tests/queues/stubsched.py says it; no real LSF
was at hand to confirm the wording. Another text only means a marked calculation.

The libssh client does not open an ended login again: the test before the
submit fails and the launch stops with nothing sent.

The reader of `siteconfig/QueueManagers` drops the space at the end of a
`jobIdParseLeadingText`. A form behind such a text starts with `[ ]*`, or no
number is found and every submit fails (`ecce_launch_move` tests Slurm's).
