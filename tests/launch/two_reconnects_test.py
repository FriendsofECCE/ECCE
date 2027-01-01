#!/usr/bin/env python3
"""Two windows catch up the same job at the same moment.

A job's monitor is stopped as at logout, so the calculation waits. Then two
catch-ups start together, as the session start and a Reconnect may. Only one
monitor may watch the job after that: with two, the second removes the results
the first has stored, and both write them. The job ends Complete.

    tests/launch/two_reconnects_test.py [--build build-cmake] [--keep]

Exit status 77 (CTest SKIP) without the built binaries.
"""

import argparse
import os
import signal
import sys
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import harness  # noqa: E402
from harness import say  # noqa: E402

CODE = """#!/bin/sh
echo ' **** **** ******  **  PROGRAM STARTED AT  2026-01-01 00:00:00.000'
sleep 25
echo ' ENERGY| Total FORCE_EVAL ( QS ) energy [a.u.]:   -17.123456789012345'
echo '  **** **** ******  **  PROGRAM ENDED AT   2026-01-01 00:00:01.000'
"""


def monitors(home, names):
    """The pids of this session's monitors."""
    found = {}
    for entry in os.listdir("/proc"):
        if not entry.isdigit():
            continue
        try:
            with open("/proc/%s/environ" % entry, "rb") as h:
                env = h.read() + b"\0"
            exe = os.path.basename(os.readlink("/proc/%s/exe" % entry))
            with open("/proc/%s/stat" % entry) as h:
                parent = int(h.read().rpartition(")")[2].split()[1])
        except OSError:
            continue
        if ("ECCE_HOME=%s\0" % home).encode() in env and exe in names:
            found[int(entry)] = (parent, exe)
    #  A monitor forks a copy of itself that hands the login to its store and
    #  lives until the store has read it: not a second monitor.  The store
    #  itself is a child of eccejobmaster (no sh between them): it counts.
    return [pid for pid, (parent, exe) in found.items()
            if parent not in found or found[parent][1] != exe]


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", help="the build tree (default: $ECCE_TEST_BUILD, else build-cmake)")
    ap.add_argument("--keep", action="store_true")
    args = ap.parse_args()
    build = harness.buildtree.find(args.build)
    harness.prerequisites(build, ())
    s = harness.Session(build, "two-reconnects", {"CP2K": "/bin/true"},
                        local=True, keep=args.keep)
    code = os.path.join(s.state, "cp2k-standin")
    with open(code, "w") as h:
        h.write(CODE)
    os.chmod(code, 0o755)
    s.registerMachine("localhost", "Shell", {"CP2K": code})
    deck = os.path.join(s.state, "a.cp2kin")
    with open(deck, "w") as h:
        h.write("&GLOBAL\n  RUN_TYPE ENERGY\n&END GLOBAL\n")
    try:
        if not s.check(s.services(True), "services came up"):
            return 1
        runs = os.path.join(s.state, "run")
        os.makedirs(runs, exist_ok=True)
        url, out = s.create("twice", "cp2k_es", deck, "cp2k.cp2kin", runs,
                            extra=("procs=1", "queue=normal", "nodes=1",
                                   "wall=0 1:0"))
        if not s.check(url is not None, "calculation created"):
            say(out)
            return 1
        rc, out = s.launch(url)
        s.check(rc == 0, "launched")
        time.sleep(4)
        both = ("eccejobmaster", "eccejobstore")
        for pid in monitors(s.home, both):
            try:
                os.kill(pid, signal.SIGTERM)
            except OSError:
                pass
        end = time.time() + 15
        while monitors(s.home, both) and time.time() < end:
            time.sleep(0.2)
        s.check(not monitors(s.home, both), "the first monitor has ended")

        said = []
        threads = [threading.Thread(target=lambda: said.append(s.driver("catchup")))
                   for _ in range(2)]
        for t in threads:
            t.start()
        most = 0
        while any(t.is_alive() for t in threads):
            most = max(most, len(monitors(s.home, ("eccejobmaster",))))
            time.sleep(0.1)
        time.sleep(1)
        most = max(most, len(monitors(s.home, ("eccejobmaster",))))
        text = " | ".join(o.strip()[-200:] for _, o in said)
        s.check(most == 1, "one monitor watches the job (%d: %s)" % (most, text))
        state = s.waitState(url, seconds=90)
        s.check(state == "completed", "the job ends Complete (%s)" % state)
        folder = os.path.join(url[len("file://"):], "Outputs")
        s.check(os.path.exists(os.path.join(folder, "cp2k.cp2kout")),
                "its output is stored")
    finally:
        left = s.stop()
        s.check(not left, "no process left %s" % (left or ""))
    say("FAILED" if s.failures else "PASSED")
    return 1 if s.failures else 0


if __name__ == "__main__":
    sys.exit(main())
