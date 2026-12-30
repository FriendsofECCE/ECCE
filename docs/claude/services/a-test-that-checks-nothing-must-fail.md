---
type: rule
title: "A GUI test script that ran no check must fail, not pass"
area: services
section: "Pitfalls"
paths: ["tests/apps/checks.py", "tests/apps/checks_test.py", "tests/apps/run_tests.py", "tests/apps", "tests/guard", "tests/summary.py", "tests/tools/tests_check_something_test.py", "tools/offload/remote-run.sh"]
issues: [1309, 1307, 1301, 1279]
---
**Exit 0 means "the checks ran and passed", never "no check ran".**
Each script used to end `return 1 if failures else 0`, so a body that was
skipped -- an early `return`, a `continue` over every case, a discovery
that found nothing -- reported PASS. `run_tests.report()` did the same with
an empty `Results`: "PASS  0 apps checked".

- **Declare the count**: `CHECKS = checks.Checks(N, "name")`, `check =
  CHECKS`, `return CHECKS.report()`. Fewer recorded checks than declared
  fails with "only N of M checks ran". `Checks(0)` is refused.
- **Dynamic work**: `CHECKS.expect(per_case * len(cases))` once the cases
  are known; an empty case list still leaves one expected check, so a
  selector that matches nothing (`ECCE_AUFBAU_ONLY=typo`) fails.
- **A skip is stated**: `CHECKS.skip(reason)` reports 77. A skip inferred
  from an empty run is the bug, not the escape hatch.
- **Own `checkApp`**: end with `CHECKS.recordOn(results)`; it adds the
  failures and the count to the harness's `Results`.
- `run_tests.py` fails a run that swept no app and ran no check module, and
  a `--check MODULE` whose `check()` recorded neither a check nor a failure.

**The guard for every script, without an edit in it: `tests/guard`.**
CMakeLists.txt puts it on `PYTHONPATH` of every test; Python loads it first.
It notes which *check lines* of the script ran (an assert, a call named like
a check, an `if` that records a failure: `checklines.py`).

- Exit 0 with none run becomes 1, or 77 when the script printed `SKIP...`.
  So 77 is "skipped" for every test. Needs Python 3.12; an older one runs
  the tests unguarded.
- **Fixed lines at the end**: `CHECKS: 12 of 14 check lines ran`,
  `PARTLY SKIPPED: rotation: no xdotool`, `SKIPPED: no gmx`. A part is told
  by `print("SKIPPED rotation: no xdotool")`; nothing else to do.
- It counts lines, so **one check that ran is enough**: a body left after its
  first check still passes. `tests/summary.py` lists such tests under "Passed
  with few of their checks run"; `checks.Checks(N)` is what makes them fail.
- **`# ecce-checks: N` in the script** turns the line guard into a count:
  calls of check-named functions (made outside a check function), asserts
  and failure-recording `if`s, each run counted; fewer than N fails, 0 is
  refused. Only scripts that declare it pay for the CALL events.
- `tests_check_something_test.py` refuses a script without a check line, and
  `if not check(...)` where `check()` returns nothing.
- ctest prints no output of a skipped test, even with `--output-on-failure`:
  the reason is in the table of `summary.py` at the end, or in LastTest.log.
- `ctest ...; echo rc=$?` ends with 0. `remote-run.sh` therefore reads
  "Errors while running CTest" in its log before it says PASS.
- What a test starts is not judged (the guard takes itself off
  `PYTHONPATH`), so the scripts inside `tests/apps/hosted_suite.py` are
  guarded only in their own ctest entries.
