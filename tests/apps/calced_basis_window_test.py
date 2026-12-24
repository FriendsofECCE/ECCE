#!/usr/bin/env python3
"""
The basis window of an editor without a Set-up tab shows what was assigned.

An editor in a window of its own has the basis panel in a second window.
"setup basis" answers with what that window draws; every change has to reach
it, and a command it can't do has to say so.

Same installed tree, isolation and services as run_tests.py.  Exit 77
(skip) without an install or Xvfb.
"""

import os
import re
import shutil
import sys

import calced_script_solvation_test as base

fixture, run_tests, sym = base.fixture, base.run_tests, base.sym

# command -> what its answer has to hold
STEPS = [
    ("setup basis clear", r"area=basis frame=shown .* assigned=$"),
    ("setup basis pick 6-31G*", r" picked=6-31G\* "),
    ("setup basis all", r" assigned=All_atoms:_6-31G\*$"),
    ("setup basis assign 3-21G @ O", r" assigned=H:_6-31G\*\|O:_3-21G$"),
    ("setup basis remove ecp", r"^nothing to remove$"),
    ("setup basis tight O 0 1", r" assigned=H:_6-31G\*\|O:_3-21G"),
    ("setup basis plot O 6-31G* ; d", r"^plot="),
    ("setup basis plot H 6-31G ; d", r"^no d functions on H$"),
    ("setup basis polish", r"^no such basis command: polish$"),
    ("setup basis clear", r" assigned=$"),
]


def basisWindow(display, project):
    calc = base.makeCalc(project, "window", base.SOURCE)
    steps = []
    for command, _want in STEPS:
        steps += [command, "wait 2500"]
    log = base.runScript(display, calc, steps)
    for command, want in STEPS:
        m = re.search(r"ECCE_CALCED_SCRIPT: %s: (.*)" % re.escape(command), log)
        got = m.group(1).strip() if m else None
        if m:
            log = log[m.end():]
        sym.check(got is not None and re.search(want, got) is not None,
                  "%s (%s)" % (command, got), run_tests._tail(log, 15))


def main():
    def checkApp(display, name, results, verbose=False):
        folder = os.path.join(fixture.stateDir(), "basiswindow-localdata")
        shutil.rmtree(folder, ignore_errors=True)
        project = os.path.join(folder, "users", "local", "p")
        os.makedirs(project)
        shutil.copy(base.PROJECT_META, os.path.join(project, ".ecce-meta"))
        os.environ["ECCE_LOCAL_DATA"] = folder
        restorePrefs = fixture.settleUpgradeNotices()
        try:
            basisWindow(display, project)
        finally:
            restorePrefs()
            os.environ.pop("ECCE_LOCAL_DATA", None)
        if sym.failures:
            results.fail("calced-basis-window", "%d wrong: %s"
                         % (len(sym.failures), "; ".join(sym.failures)))
    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "calced"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
