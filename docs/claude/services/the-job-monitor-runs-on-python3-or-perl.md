---
type: rule
title: "The job monitor and the IRC helper run on python3 3.6+ or, failing that, Perl (#868)"
area: services
paths: [src/comm/commxt/JobStore.C, src/comm/commxt/Launch.C, scripts/eccejobmonitor, scripts/eccejobmonitor.pl, scripts/gensub, tests/parsers/eccejobmonitor_parity_test.py, tests/launch/run_tests.py]
issues: [868]
---
Perl left ECCE because Windows has none, but many HPC hosts have only Perl or
an old python3, so a compute host needs python3 >= 3.6 OR Perl 5.

- `Launch` copies both `eccejobmonitor` and `eccejobmonitor.pl` to the run
  directory and `validateRemoteInterpreter` fails the launch (naming both) when
  the host has neither.
- `eccejobstore`'s `initMon` picks on the host, at every start and reconnect:
  `python3 -c` version test, else `perl -e`, else `fail`. It logs "Compute host
  runs the job monitor with <python3|perl>". `ECCE_MONITOR_INTERPRETER=perl`
  skips the python test (ctest `launch_perl_monitor`). Local jobs have python3.
- gensub's ORCA IRC step writes `ecce_ircend.py` and `ecce_ircend.pl` and a
  `command -v python3` + version test in the job script chooses.
- `scripts/eccejobmonitor.pl` is SHIPPED, never run on the client, and only
  `parsers_eccejobmonitor_parity` keeps it in step with the Python monitor:
  release-critical, so it must run wherever perl exists; it prints SKIPPED where
  perl is missing. No package Depends on or Recommends perl.

**The queue's "ended" is not the end of the output.** Slurm's COMPLETING, or a
shared disk's delay, can come before the last lines and `.ecce.status` are
visible. `JobEndWait` waits for the status once, and `JobOutputGet` then reads
the output again before anything is sent as final; without it the calculation
was Complete without its last properties. Test:
`tests/parsers/monitor_late_end_test.py` (both monitors).
