#!/usr/bin/env python3
"""
The Poses panel says why it is empty (#1407).

A Vina docking calculation with no results is opened in the Builder in each
run state.  A submitted run has a Poses panel with no members and a reason
(not finished / failed or stopped / finished with none); a calculation that
was never submitted has no panel.  Stored states are written into the
calculation's metadata and read by the Builder on opening; the script hook
`poses status` reports the panel.  Exit 77 (skip) without an install or Xvfb.
"""
import os
import re
import shutil
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps               # noqa: E402
import progress_box_test as box   # noqa: E402
import run_tests          # noqa: E402
import symmetry_find_test as sym  # noqa: E402

failures = []

# state, what `poses status` must report ("" = no panel at all)
CASES = [("Running", "members=0 reason=No poses yet: the run has not finished."),
         ("Killed", "members=0 reason=No poses: the run failed or was stopped"),
         ("Failed", "members=0 reason=No poses: the run failed or was stopped"),
         ("Complete", "members=0 reason=No poses: the run finished but produced none"),
         ("Created", "")]


def check(ok, what, detail=""):
    print("%s  %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        failures.append(what)
        if detail:
            print(detail)


def makeVina(project, name, state):
    calc = box.makeCalc(project, name, state, None)
    meta = os.path.join(calc, ".ecce-meta")
    text = open(meta).read().replace(box.NS + "runtype\t\tGeometry",
                                     box.NS + "runtype\t\tDocking (Vina)")
    open(meta, "w").write(text)
    shutil.rmtree(os.path.join(calc, "Props"), ignore_errors=True)
    os.makedirs(os.path.join(calc, "Props"))
    return calc


def run(display):
    data = tempfile.mkdtemp(prefix="ecce-poses-empty-")
    try:
        project = os.path.join(data, "users", "local", "poses-empty")
        os.makedirs(project)
        shutil.copy(box.PROJECT_META, os.path.join(project, ".ecce-meta"))
        os.environ["ECCE_LOCAL_DATA"] = data
        for state, want in CASES:
            calc = makeVina(project, "vina-" + state.lower(), state)
            log = sym.scripted(display, "builder", "ECCE_BUILDER_SCRIPT",
                               ["wait 4000", "poses status", "quit"],
                               "file://" + calc + "/")
            m = re.search(r"poses status: (.*)", log)
            got = m.group(1) if m else ""
            if want:
                check(got.startswith(want), "%s: panel says '%s' (got '%s')"
                      % (state, want, got), run_tests._tail(log, 12))
            else:
                check("no ensemble panel" in got,
                      "%s: never submitted, so no Poses panel (got '%s')" % (state, got),
                      run_tests._tail(log, 12))
    finally:
        shutil.rmtree(data, ignore_errors=True)


def main():
    def checkApp(display, name, results, verbose=False):
        run(display)
        if failures:
            results.fail("poses-empty", "Poses panel: %s" % "; ".join(failures))
    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "builder"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
