#!/usr/bin/env python3
"""From the Organizer's start to the first ssh call of a remembered SSH folder (#1300).

One remembered SSH folder, reached through tests/apps/fakessh/ssh with no
delay, connects at start.  ECCE_SSH_TIMING=1 with the clock set as the
wrapper is started gives a line for each start step; the first ssh call must
come within BOUND of the `ecce-organizer` wrapper's first line.  The table of
steps and the gaps between them is printed in every run, so a slow start
names the step that holds it.
Exit 77 (skip) without an install or Xvfb.
"""
import os
import re
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import run_tests  # noqa: E402
import checks     # noqa: E402
import ssh_connect_async_test as sca  # noqa: E402

BOUND = 5.0     # seconds from the wrapper's start to the first ssh call
STARTS = 2      # the first start also fills caches; judge the second

CHECKS = checks.Checks(2 * STARTS, "start to first ssh")
check = CHECKS


def table(steps):
    rows, last = [], None
    for ms, step in steps:
        rows.append("%7d ms  +%6d  %s" % (ms, ms - last if last is not None else 0, step))
        last = ms
    return "\n".join(rows)


def once(display, n):
    out = {}

    def wait(org):
        end = time.monotonic() + 30
        while time.monotonic() < end and not org.sshCommands():
            time.sleep(0.05)
        out["commands"] = org.sshCommands()

    org = sca.Organizer(display, 1,
                        env={"ECCE_SSH_TIMING_START": "%d" % (time.time() * 1e6)})
    with open(org.path("delay"), "w") as h:
        h.write("0")
    result = org.run(wait)
    steps = sca.timingSteps(result.log or "")
    print("  start %d, the steps on the wrapper's clock:\n%s" % (n, table(steps)), flush=True)
    begun = [ms for ms, s in steps if s == "ecce-organizer: starts"]
    ssh = [ms for ms, s in steps if re.match(r"start \S*ssh", s)]
    check(not result.crashed and out.get("commands") and begun and ssh,
          "start %d: the Organizer ran and called ssh" % n, (result.log or "")[-1500:])
    took = (ssh[0] - begun[0]) / 1000.0 if begun and ssh else 99.0
    print("  start %d: first ssh call %.2f s after the wrapper started" % (n, took), flush=True)
    check(took <= BOUND, "start %d: the first ssh call comes within %.0f s of the start"
          % (n, BOUND), "%.2f s" % took)


def main():
    def check_app(display, name, results, verbose=False):
        for n in range(1, STARTS + 1):
            once(display, n)
        CHECKS.recordOn(results)
    run_tests.checkApp = check_app
    sys.argv = [sys.argv[0], "--app", "organizer"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
