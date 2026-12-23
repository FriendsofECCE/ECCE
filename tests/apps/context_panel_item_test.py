#!/usr/bin/env python3
"""
The calculation panel outlives its tree item (#1431), headless.

A running calculation is selected, then its tree item is deleted (hook
"dropitem", as a tree reload or a move does): the tree selects nothing and
the panel stays on screen until the selection moves on.  A job notice for
the calculation then reaches the panel, as a progress message does.  Before
the fix the panel read the freed item and the Organizer died on SIGSEGV in
CalculationContextPanel::getUrl().  Afterwards the panel must still name its
calculation, the notices must be handled, and selecting the calculation
again must build a working panel.

Same installed tree and isolation as progress_box_test.py.  Exit 77 (skip)
without an install or Xvfb.
"""

import os
import re
import shutil
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps               # noqa: E402
import progress_box_test as box   # noqa: E402
import run_tests          # noqa: E402

failures = []


def check(ok, what, detail=""):
    print("%s %s%s" % ("ok   " if ok else "FAIL ", what,
                       ("\n      " + detail) if (detail and not ok) else ""))
    if not ok:
        failures.append(what)
    return ok


def run(display):
    data = tempfile.mkdtemp(prefix="ecce-panelitem-data-")
    work = tempfile.mkdtemp(prefix="ecce-panelitem-")
    try:
        project = os.path.join(data, "users", "local", "panelitem-test")
        os.makedirs(project)
        shutil.copy(box.PROJECT_META, os.path.join(project, ".ecce-meta"))
        now = time.time()
        stamp = {"sent": now - 20, "at": int(now - 20)}
        running = box.makeCalc(project, "water-running", "Running",
                               box.STORED.format(**stamp))
        url = "file://" + running
        cmds = os.path.join(work, "commands")
        with open(cmds, "w") as handle:
            handle.write("\n".join([
                "summary " + url,
                "dropitem " + url,
                "contact %s lost %d" % (url, int(now - 600)),
                "contact %s ok" % url,
                "progressbox",
                "summary " + url,
                "progressbox",
            ]) + "\n")
        result = apps.run(display, "organizer", windowTimeout=60, settle=45,
                          env={"ECCE_TEST_ORGANIZER": cmds,
                               "ECCE_ORGANIZER_OPEN": url,
                               "ECCE_LOCAL_DATA": data})
        log = result.log or ""
        tail = run_tests._tail(log, 12)
        check(not result.crashed and "ended by SIG" not in log,
              "the Organizer survives a job notice after its tree item was "
              "deleted", tail)
        drops = re.findall(r"ECCE_TEST_ORGANIZER: dropitem.*?: (ok, panel .*"
                           r"|not in the tree)", log)
        check(drops == ["ok, panel " + url],
              "the panel still names its calculation", "%r\n%s" % (drops, tail))
        boxes = box.answers(log, "progressbox")
        check(len(boxes) == 2 and "stateicon=plain" in boxes[1],
              "a panel made afterwards works", "%r\n%s" % (boxes, tail))
    finally:
        shutil.rmtree(data, ignore_errors=True)
        shutil.rmtree(work, ignore_errors=True)


def main():
    def checkApp(display, name, results, verbose=False):
        run(display)
        if failures:
            results.fail("panelitem", "context panel item: %s" % ", ".join(failures))
    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "organizer"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
