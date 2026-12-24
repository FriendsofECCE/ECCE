---
type: map
title: "All umbrella windows in one job: gromacs.gmxwin, the per-window state files and Join= (#1506)"
area: codereg
section: "GROMACS"
paths: [scripts/gensub, scripts/ecce_umbrella.py, scripts/eccejobmonitor, scripts/eccejobmonitor.pl, scripts/parsers/gromacs.desc, scripts/parsers/gromacs.windows, src/comm/commxt/Launch.C, src/comm/commxt/JobStore.C, include/comm/JobFailureReason.H, tests/gromacs_md/windows_job_test.py, tests/launch/gromacs_windows_job_test.py, tests/parsers/monitor_join_test.py]
issues: [1506, 762, 949]
---
`ecce-umbrella pack` writes the input `gromacs.gmxwin` (one `%window N DIST
member cksum size` line per window, then the two `.mdp` as `%section`s with
the distance as a placeholder) and `window_starts.gmxtgz`. The ending is its
own so that an older ECCE stops at grompp instead of running one window.
`gromacsWindows` in gensub runs the windows one after the other, each in
`wNN`; a failed one does not stop the next.

- **State.** `wNN/ecce-window` holds one line, `ECCE-WINDOW N DIST state phase
  ps of [reason]`, written and then renamed. `Join=<glob>` beside `File=` in a
  `.desc` makes the monitor (Python and Perl) join such files into the `File=`
  name, sorted by length and then name (w99 before w100), at most every
  3 x `timePauseReadLine`; a change counts as output, so a silent job is not
  called stalled. The text becomes WINDOWSTATE, windows separated by `|`,
  because a stored text loses its line ends. "running" with the job over means
  stopped at that ps, "waiting" means never run.
- **The archive is binary.** A stored file read as a stream ends at its first
  NUL byte, so Launch copies `.gmxtgz` and `.gmxtpr` through an SFile
  (`isBinaryInput`). Every window checks the cksum of its own structure.
- **Results** come back as `wNN_topol.tpr`, `wNN_pullf.xvg`, ... : named by
  Launch (`windowResults`) and kept by JobStore (`isMdResult`), both needed.
- **Told to stop is not a crash.** gensub's trap writes status 302, and the
  monitor sends the same 302 when there is no status file at all. The monitor
  joins the table in both cases, so the table does not tell them apart: the
  line `ECCE-WINDOWS stopped:` in the output does, which only the job's own
  trap writes. JobStore's `cleanup()` then makes it Incomplete, with the
  finished windows; without the line it stays a system failure, and a cancel
  from ECCE stays Killed. A scheduler's time limit arrives as 305.
- **Comparing PMFs:** beyond the outer windows a PMF is made of tails and
  differs by many kJ/mol between equal runs; compare only over the range where
  windows sit.
