---
type: pitfall
title: "Waiting for an offload job: pgrep matches itself, and a lost ssh used to kill the run"
area: services
section: "Pitfalls"
paths: ["tools/offload/run-offload.sh", "tools/offload/remote-run.sh", "tests/tools/offload_orphans_test.py"]
issues: []
---
**Wait for an offload job by running `run-offload.sh` itself as the background
command.** Its exit status is the job's, and the harness reports when it ends.

A polling waiter of the shape

    until ! pgrep -f "run-offload.sh --host nerdegg wip/1415-mmcif"; do sleep 20; done

never ends, whatever the job does: `pgrep -f` matches whole command lines, and
the polling shell's own command line contains the pattern, so it matches
itself. Four such waiters were left hanging in December 2026 before anyone
looked at what `pgrep` was actually matching; each looked like "the gate is
still running", which is why the wrong cause (a lost connection) was blamed.

**A lost ssh no longer throws the run away.** The host's watchdog used to see
its ssh parent disappear and cancel the job within 5 s — after six hours of
`ctesti` a single blink cost the whole run, and the result had to be dug out
of the host's log by hand. Now the wrapper reconnects with
`remote-run.sh --follow <jobid>`, which streams the log lines the client
missed and ends with the job's recorded exit status (`locks/rc-<jobid>`,
written however the job ends). The watchdog cancels only when nothing has
touched `locks/alive-<jobid>` for `RECONNECT_WINDOW` seconds (900), which a
following client does on every poll. A client that is really gone still frees
the slot, just later.

**Do not edit `run-offload.sh` or `remote-run.sh` while a job is using them.**
Bash reads a script lazily, by byte offset, so an edit that moves the text
after the point the running shell has reached makes it resume in the middle of
something else. `remote-run.sh` is safe once sent (it goes to the host on
stdin at the start), but the local wrapper sits in its wait loop for hours.
To run a changed wrapper while a job is in flight, copy both scripts to a
scratch directory and run the copy: `run-offload.sh` finds `remote-run.sh`
beside itself, so a copied pair is self-contained.

**Gate GUI tests with `ctesti`, never `ctest`.** The `ctest` mode builds but
does not install, so every `apps_*` test runs against whatever `/opt/ecce`
holds on the host - on nerdegg a months-old package. The failures look like
the branch's own: a script hook added last week is an `unknown command`, a
panel added for #1407 is "no ensemble panel", and a width check measures the
old layout. `ctesti` installs the ref into the job's own tree first and
points `ECCE_TEST_HOME`/`ECCE_TEST_WRAPPERS` at it (2026-12-10, #1417).
