---
type: map
title: "All umbrella windows in one job: gromacs.gmxwin, the per-window state files and Join= (#1506)"
area: codereg
section: "GROMACS"
paths: [src/dsm/edsiimpl/UmbrellaWindows.C, src/apps/builder/PullPanel.C, src/apps/builder/Builder.C, src/wxgui/mdtools/MDEdBase.C, src/apps/launcher/LaunchPanel.C, tests/apps/umbrella_panel_test.py, scripts/gensub, scripts/ecce_umbrella.py, scripts/eccejobmonitor, scripts/eccejobmonitor.pl, scripts/parsers/gromacs.desc, scripts/parsers/gromacs.windows, src/comm/commxt/Launch.C, src/comm/commxt/JobStore.C, src/comm/commxt/JobCatchUp.C, include/comm/JobFailureReason.H, tests/gromacs_md/windows_job_test.py, tests/gromacs_md/windows_again_test.py, tests/gromacs_md/windows_restart_test.py, tests/launch/gromacs_windows_job_test.py, tests/parsers/monitor_join_test.py]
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
- **Run again.** `wNN/ecce-input` is a window's key: cksum of the settings, the
  topology files and its own distance and structure; the done line carries it as
  `key=`. The job script keeps a window whose key is unchanged. Launch sends
  `ecce-windows.have` (`UmbrellaWindows::held`: done, with all five files
  stored), so a window that only ECCE still has is not computed either; it is
  sent without any too, or the list of an earlier run would stay.
- **What must not remove the results:** Reset for Rerun goes through
  `UmbrellaWindows::resetKeeping` (Organizer, editors, `launchjob rerun`), not
  through `TaskJob::resetForRerun`, which Duplicate for Rerun needs to empty its
  copy. `JobCatchUp::reconnect` skips its two removals. A reset of the pull run
  leaves the windows task alone. Re-Parse Outputs refuses GROMACS before it
  removes anything: keep that order if it ever learns to parse MD.
- **A stale table:** a task made Ready again keeps the last run's WINDOWSTATE
  until the monitor sends the next, "running" included.
- **Short files.** JobStore's `arrivedShort` holds back only `wNN_` files of such
  a task. They are complete before their size is sent (copied and renamed at the
  window's end). Any other code's log or restart file may be rewritten, shrink
  or go away between the size and the copy, and naming it would turn a good job
  Incomplete.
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
- **The item** `<pull>-windows` (`UmbrellaWindows::createAll`) has
  `ecce:umbrella.role` = `windows` and `ecce:umbrella.window` = its LAST
  window's number, so that later windows are numbered on. The equilibration's
  .mdp is made with the model of an Equilibrate task and its TaskType put into
  the XML: the serializer writes the type of the task at the model's URL, which
  is a Dynamics task. `apps_umbrella_panel` compares both .mdp with those of a
  window task.
- **The table on the page** is of another calculation than the panel's:
  `Builder::tellPullPanels` passes WINDOWSTATE and state messages on, and the
  panel reads the stored file again (a pooled task keeps its old property).
- **The MD editor must not save the item** (`runsAllWindows` in MDEdBase.C): it
  would write a `gromacs.mdp` beside the windows' input.
- **Launcher text:** a task's `ecce:launch.note` is said once when the Launcher
  opens on it while it is Ready.
- **Comparing PMFs:** beyond the outer windows a PMF is made of tails and
  differs by many kJ/mol between equal runs; compare only over the range where
  windows sit.
