---
type: pitfall
title: "Where the window stops answering: ECCE_STALL_LOG and the pauses found"
area: services
paths: [src/wxgui/ewxClasses/ewxStallLog.C, src/comm/commtools/EcceShell.C, include/wxgui/ewxStallLog.H, src/comm/commtools/RunMgmt.C, src/apps/organizer/CalcMgr.C, src/apps/organizer/ReconnectSelected.C, tests/apps/organizer_stalls_test.py, tests/apps/remote_stalls_test.py, src/apps/machbrowser/MachineBrowser.C, src/comm/commtools/TailSource.C, src/wxgui/comm/WxTailWindow.C, src/wxgui/comm/WxCalcImport.C, src/comm/commxt/JobParser.C, tests/apps/large_result_stalls_test.py, tests/apps/import_cancel_test.py, src/apps/builder/Builder.C]
issues: [628]
---
`ECCE_STALL_LOG=<file>` (any ewxApp program) logs every pause of the event
loop over 0.3 s with the GUI thread's calls, taken every 0.5 s by SIGURG. The
signal interrupts poll/sleep in the GUI thread (EINTR), so set it only to
measure. No calls on Windows. Programs have no exported names: the log says
`organizer+0x1234`; `nm -C` on the unstripped program gives the function
(`addr2line` takes minutes on it).

Measured with 300 calculations and 5 s per remote command:

| Action | Pause before | After | Call |
|---|---|---|---|
| Terminate | 25.6 s | < 0.3 s | `RunMgmt::terminate`: login and 4 commands |
| Check Job on Machine | 5.2 s | 0.3 s | `RunMgmt::checkOnMachine`: `execout` |
| Start | 2.0-2.5 s | same | `ResourceDescriptor::parseResourceDescriptorFile` (DOM node lists walked by index), `registerLocalMachine` (`ProcessMachine::run`) |
| Reconnect | under 2 s | 1.7 s | `PropertyTask::deleteProperties`: one rename per property; login and copy already run on a worker |
| Open a project | 0.7-0.95 s | same | table fill: `Ecce::serverUser` reads the preferences per icon |
| Open the editor | 0.4-0.5 s | same | `InputVerifier::run`, building the panels |

- `RunMgmt::terminate` and `checkOnMachine` take the same login and remote
  functions as `JobCatchUp`. The worker holds copies only; `killRequested` is
  written on the GUI thread, between the look at the run directory and the
  request. After a Cancel during the request it stays set, since the request
  may still take effect.
- The wait handles events: look the tree item up by address again after
  `terminateCalc`. A Cancel ends the whole batch.
- Tail (6.4 s with 3 s per answer), Clean Run Directory and the Machine
  Browser's queries ran on the GUI thread too. Tail and Clean now wait as
  Terminate does. The Machine Browser has no nested loop: the worker owns a
  `Query`, a timer looks at it, and a closed window only drops it.
- A Tail window's source is closed on a worker (up to 3 s of answers).
- Shell in Run Directory and Tail in a terminal (`CalcMgr::openTerminal`):
  the login waits as Tail's does, the directory checks and the terminal's
  start run in the remote work (`EcceShell::sshTerminal` over that login).
  The terminal may still appear after a Cancel during the checks.
  Before: 2 answers of the slow machine or more in the window's thread.
- Still ssh on the GUI thread by reading the code: the shell after Stage
  Launch and the Launcher's Open Shell (`EcceShell` with its own login),
  `updateCacheFromComputeHost`.
- `RCommand::execout` output ends its lines in CR LF. An answer of the
  `ECCE_TEST_ORGANIZER` hooks that held a CR (Clean Run Directory's message)
  became two answers for Python's `splitlines()`: every later command in
  `remote_stalls_test.py` read the answer of the one before, so Launch did
  not wait for its submit and the Launcher was asked while that launch still
  ran. The Organizer now writes a CR as a space; tests read answers split on
  LF only (`open(..., newline="")`).
- A control socket path over 108 bytes silently turns the fake ssh of a test
  off (ECCE uses its built-in client): keep `ECCE_SSH_CONTROL_DIR` short.

- An import reads the output for its name, for its code (one `grep` of the
  whole file per code before the right one) and with the code's import script:
  4.1 s for 5 MB, 15.7 s for 37 MB.
  `JobParser::ReadFn` runs these in the worker, in a shell and a folder that
  belong to the worker (a shared `Reading`), so a Cancel can leave it alone.
  The code patterns are read and the calculation is written on the GUI thread;
  0.65 s (5 MB) of writing stay there. The Builder's import does the same:
  9.8 s became 1.8 s for 11 MB. The example sets hand in no `ReadFn`; they copy
  stored results and update a progress window between calculations.
- After a refused or cancelled import the calculation must also leave
  `EDSIFactory`'s pool (`removePoolResource`): `getResource` answers from there
  first, with the old properties, to the next import of the same name.
- Launch to a slow machine: under 0.3 s. First Viewer: 1.1 s with a 5 MB and a
  37 MB output alike, spent on building its panels and on the first drawing.

Tests: `apps_import_cancel_organizer`, `apps_import_cancel_builder`, `apps_large_result_stalls`, `apps_organizer_stalls`, `apps_remote_stalls_slow`, `apps_remote_stalls_silent`.
