#!/usr/bin/env python3
"""Launch warns when the code is not installed on the machine (#1422).

A job submitted to a machine where the code is not there was accepted without
comment and failed on the machine.  Launch now looks for the program the
machine entry registers, before the deck is made, and warns; the user decides
(Launch anyway), so it never blocks.

Three states of CONFIG.localhost, each launched through launchjob with
LAUNCHJOB_WARNING=cancel:
  a path that is not there   -> "was not found at ..."
  no path for the code       -> "has no program registered for ..."
  a path that is there       -> no program warning at all

    tests/launch/code_missing_test.py [--build build-cmake] [--keep]

Exit status 77 (CTest SKIP) without the built binaries.
"""

import argparse
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)

import harness  # noqa: E402
from harness import say  # noqa: E402

failures = []

MISSING = "/nonexistent/ecce-test/cp2k"


def check(ok, what):
    say("  %s %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        failures.append(what)
    return ok


def config(s, codes):
    """Rewrite CONFIG.localhost: the code paths the launch is to find."""
    with open(os.path.join(s.state, ".ECCE", "CONFIG.localhost"), "w") as h:
        h.write("".join("%s: %s\n" % kv for kv in codes.items()))
        h.write("perlPath: /usr/bin\n")


def launch(s, url):
    rc, out = s.driver("launch", url, extra={"LAUNCHJOB_WARNING": "cancel"})
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", help="the build tree (default: $ECCE_TEST_BUILD, else build-cmake)")
    ap.add_argument("--keep", action="store_true")
    args = ap.parse_args()
    build = harness.buildtree.find(args.build)
    harness.prerequisites(build, ())
    if not os.access(harness.buildtree.exe(os.path.join(build, "launchjob")), os.X_OK):
        harness.buildtree.missing("launchjob is not built in %s" % build)

    s = harness.Session(build, "codemissing", {"CP2K": MISSING},
                        local=True, keep=args.keep)
    try:
        if not s.services(True):
            check(False, "services came up")
            return 1
        work = os.path.join(s.state, "decks")
        rundir = os.path.join(s.state, "run")
        os.makedirs(work, exist_ok=True)
        os.makedirs(rundir, exist_ok=True)
        deck = os.path.join(work, "a.cp2kin")
        open(deck, "w").write("&GLOBAL\n  RUN_TYPE ENERGY\n&END GLOBAL\n")

        url, out = s.create("missing", "cp2k_es", deck, "cp2k.cp2kin", rundir,
                            extra=("procs=1",))
        if not check(url is not None, "calculation created"):
            say(out)
            return 1

        #  1. The registered program is not on the machine.
        out = launch(s, url)
        named = "was not found at " + MISSING
        if not check("launch warning:" in out and named in out,
                     "a program that is not there is named before the submit"):
            say(out)
        check("CP2K" in out, "the warning names the code")
        check("Register Machines" in out, "and says where the path is set")
        check("launch cancelled" in out, "it is the user's decision (Cancel stops it)")

        #  2. The machine entry registers no program for the code at all.
        config(s, {})
        out = launch(s, url)
        if not check("has no program registered for localhost" in out,
                     "no registered path is a warning of its own"):
            say(out)

        #  3. The program is there: nothing is said about it.
        config(s, {"CP2K": "/bin/true"})
        out = launch(s, url)
        check("was not found at" not in out and "no program registered" not in out,
              "a program that is there raises no warning")
    finally:
        s.stop()

    say("%d failure(s)" % len(failures))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
