#!/usr/bin/env python3
"""Reset for Rerun and Launch the moment a job's final state shows.

When the state reads final, the job store must be done with the run folder:
a new launch puts its own monitor there at once, and an old store that still
removes its monitor files then takes the new job's with them (the new monitor
dies, the job waits). The reason of an Incomplete job is there with the state.

The store's `rm` of its monitor files is made slow (4 s) so that the order
shows every time, not only on a busy machine. The login puts the machine's
own folders (RefMachine::shellPathFor, always /bin first) before PATH, so the
slow rm goes in the registration's qmgrPath, which comes first of them.

    tests/launch/rerun_at_once_test.py [--build DIR] [--server] [--keep]

Exit status 77 (CTest SKIP) without the built binaries.
"""

import argparse
import glob
import os
import shutil
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import harness  # noqa: E402
from harness import say  # noqa: E402

#  Without the end line the output is not a normal end: Incomplete, with a reason.
CODE = """#!/bin/sh
echo ' **** **** ******  **  PROGRAM STARTED AT  2026-01-01 00:00:00.000'
sleep 2
if [ -e "%s" ]; then
  /bin/rm -f "%s"
  exit 0
fi
echo ' ENERGY| Total FORCE_EVAL ( QS ) energy [a.u.]:   -17.123456789012345'
echo '  **** **** ******  **  PROGRAM ENDED AT   2026-01-01 00:00:01.000'
"""

SLOW_RM = """#!/bin/sh
case " $* " in *" eccejobmonitor.conf "*)
  echo "$(date +%%T.%%N) $PWD" >> "%s"
  sleep 4;;
esac
exec /bin/rm "$@"
"""

FINAL = ("completed", "unsuccessful", "failed", "killed", "system_failure", "waiting")


def slowRm(s, log):
    """A folder with only a slow rm in it, for the machine's qmgrPath."""
    bindir = os.path.join(s.state, "slow-rm")
    os.makedirs(bindir, exist_ok=True)
    own = os.path.join(bindir, "rm")
    with open(own, "w") as h:
        h.write(SLOW_RM % log)
    os.chmod(own, 0o755)
    return bindir


def showLogs(s, runs, launchOut):
    """What the stores and the run folder say, for a run that went wrong."""
    say("  ---- launch output\n" + launchOut[-1500:])
    for log in sorted(glob.glob(os.path.join(s.state, "tmp", "**", "atonce__*", "eccejob*.log*"),
                                recursive=True), key=os.path.getmtime):
        with open(log, errors="replace") as h:
            say("  ---- %s\n%s" % (log, h.read()[-2500:]))
    for top, _, names in os.walk(runs):
        say("  ---- %s: %s" % (top, " ".join(sorted(names))))
    rmlog = os.path.join(s.state, "slow-rm.log")
    if os.path.exists(rmlog):
        with open(rmlog) as h:
            say("  ---- slow rm calls\n" + h.read())


def untilFinal(s, url, seconds=180):
    end = time.time() + seconds
    state = ""
    while time.time() < end:
        state = s.state_of(url)
        if state in FINAL:
            return state
        time.sleep(0.1)
    return state


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", help="the build tree (default: $ECCE_TEST_BUILD, else build-cmake)")
    ap.add_argument("--server", action="store_true", help="store on a data server")
    ap.add_argument("--keep", action="store_true")
    args = ap.parse_args()
    build = harness.buildtree.find(args.build)
    harness.prerequisites(build, ())
    s = harness.Session(build, "rerunsrv" if args.server else "rerun-at-once",
                        {"CP2K": "/bin/true"}, local=not args.server, keep=args.keep)
    flag = os.path.join(s.state, "short-once")
    code = os.path.join(s.state, "cp2k-standin")
    with open(code, "w") as h:
        h.write(CODE % (flag, flag))
    os.chmod(code, 0o755)
    rmlog = os.path.join(s.state, "slow-rm.log")
    slowBin = slowRm(s, rmlog)
    #  Every run's store log stays, to show which run did what on a failure.
    os.environ["ECCE_JOB_LOGMODE"] = "yes"
    s.registerMachine("localhost", "Shell", {"CP2K": code}, config={"qmgrPath": slowBin})
    deck = os.path.join(s.state, "a.cp2kin")
    with open(deck, "w") as h:
        h.write("&GLOBAL\n  RUN_TYPE ENERGY\n&END GLOBAL\n")
    try:
        if not s.check(s.services(True), "services came up"):
            return 1
        runs = os.path.join(s.state, "run")
        os.makedirs(runs, exist_ok=True)
        url, out = s.create("atonce", "cp2k_es", deck, "cp2k.cp2kin", runs,
                            extra=("procs=1", "queue=normal", "nodes=1",
                                   "wall=0 1:0"))
        if not s.check(url is not None, "calculation created"):
            say(out)
            return 1

        open(flag, "w").close()
        rc, out = s.launch(url)
        if not s.check(rc == 0, "launched"):
            say(out[-1500:])
            return 1
        for round in (1, 2, 3):
            state = untilFinal(s, url)
            why = s.reason_of(url)
            left = harness.runFiles(runs, "eccejobmonitor.conf")
            want = ("unsuccessful", "failed") if round == 1 else ("completed",)
            s.check(state in want, "run %d ended as %s %s" % (round, state, why))
            if round == 1:
                s.check(why != "", "the reason is there with the state")
            ordered = s.check(not left, "run %d: the store was done with the run folder when "
                    "the state showed (left: %s)" % (round, left))
            say("  run %d: %s at %s" % (round, state, time.strftime("%H:%M:%S")))
            if state not in want or not ordered:
                showLogs(s, runs, out)
            if round == 3 or state not in want:
                break
            rc, out = s.driver("rerun", url)
            s.check(rc == 0 and s.state_of(url) == "ready", "Reset for Rerun: %s" % out.strip()[-200:])
            rc, out = s.launch(url)
            if not s.check(rc == 0, "launched again at once"):
                say(out[-1500:])
                break
        calls = open(rmlog).read().count("\n") if os.path.exists(rmlog) else 0
        s.check(calls >= 3, "the store's rm went through the slow one (%d times)" % calls)
    finally:
        left = s.stop()
        s.check(not left, "no process left %s" % (left or ""))
    say("FAILED" if s.failures else "PASSED")
    return 1 if s.failures else 0


if __name__ == "__main__":
    sys.exit(main())
