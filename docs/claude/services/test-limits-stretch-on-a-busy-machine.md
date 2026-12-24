---
type: rule
title: "Time limits in tests stretch with the machine; a broken program is a skip with its reason"
area: services
paths: [tests/patience.py, tests/programs.py, tests/summary.py, tests/apps/isolate.py, tests/dialogs/native_test.py, CMakeLists.txt]
issues: [1282, 474]
---
- A test that passes alone and fails in a full run was nearly always stopped by a
  limit: a subprocess limit of 10 s, a ctest TIMEOUT near the usual time.
  `patience.install()` (done by `isolate.py`, `harness.py` through it, and
  `eccejobmonitor_sim.py`) stretches every subprocess limit of 5 s and more by load
  and by `/proc/pressure`; on an idle machine nothing changes. Use
  `patience.waitFor(test, seconds)` instead of a sleep. Not for a time under test:
  those tests run alone (`RUN_SERIAL`).
- `CMakeLists.txt` multiplies every TIMEOUT by `ECCE_TEST_TIMEOUT_FACTOR` (4, at most
  7200 s), at its end: write the usual limit at the test.
- `programs.g16Problem()` and `slurmProblem()` run the program or ask for a node. Being
  on the disk is not enough: a Gaussian for another processor crashes at once.
- `tests/summary.py` prints failed, skipped, slow after every `ctest`.
  LastTest.log calls a skipped test "Passed", so a skip must print a line `SKIP: why`.
- A picture of a private X display has the pointer in the middle of the screen. Over a
  control it brings up a tooltip, which counted as thousands of different pixels.
