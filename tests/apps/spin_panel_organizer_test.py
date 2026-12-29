#!/usr/bin/env python3
"""
Surfaces panel, Spin Density, on the manual walk's route (#1598).

The Viewer is opened from the Organizer (one process, Normal layout) on a
CH3 UKS calculation; the MOs panel is switched to Spin Density and Compute
is pressed.  In that hosting the controls were laid out in the right place
but drawn at an old one, over the spin tables.  "paneloverlaps" compares
the rectangles GTK draws (ewxWindowUtils::drawnRect); it must report 0
after every step (the lines where a control is drawn away from its
laid-out place are printed).

Same installed tree, isolation and services as run_tests.py.  Exit 77
(skip) without an install or Xvfb.
"""

import os
import re
import shutil
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)

import fixture    # noqa: E402
import run_tests  # noqa: E402
import symmetry_find_test as sym  # noqa: E402
import apps  # noqa: E402
import one_process_test as op  # noqa: E402

QM_CALC = os.path.join(REPO, "tests", "ecceqm", "fixtures", "ch3-uks")
PROJECT_META = os.path.join(REPO, "tools", "screenshots", "data", "project.ecce-meta")
OVERLAPS = re.compile(r"BUILDER: paneloverlaps (\d+) pane (\S+) content (\d+) in (.*)")
DRAWN = re.compile(r"BUILDER: drawn .*")


def main():
    def checkApp(display, name, results, verbose=False):
        folder = os.path.join(fixture.stateDir(), "spinorg-localdata")
        shutil.rmtree(folder, ignore_errors=True)
        project = os.path.join(folder, "users", "local", "qm")
        os.makedirs(project)
        shutil.copy(PROJECT_META, os.path.join(project, ".ecce-meta"))
        calc = os.path.join(project, "ch3")
        shutil.copytree(QM_CALC, calc, symlinks=True)
        url = "file://" + calc
        cmds = os.path.join(folder, "commands")
        open(cmds, "w").close()
        script = os.path.join(folder, "viewer.scr")
        with open(script, "w") as handle:
            handle.write("\n".join([
                "wait 8000", "background 1 1 1", "panel MOs", "wait 5000",
                "paneloverlaps", "mofield Spin Density", "wait 1500",
                "paneloverlaps", "mopanel compute", "wait 5000",
                "paneloverlaps", "wait 1500", "quit"]) + "\n")
        restorePrefs = fixture.settleUpgradeNotices()

        def inspect(_display):
            # as the walk does: select, Tools menu, Viewer...
            for line, wait in (("select " + url, 3), ("toolsmenu " + url, 3),
                               ("toolsclick Viewer...", 60)):
                with open(cmds, "a") as handle:
                    handle.write(line + "\n")
                time.sleep(wait)

        try:
            op.setLayout(display, "normal")
            result = apps.run(display, "organizer", windowTimeout=60, settle=20,
                              env={"ECCE_ONE_PROCESS": "1",
                                   "ECCE_TEST_ORGANIZER": cmds,
                                   "ECCE_BUILDER_SCRIPT": script,
                                   "ECCE_BUILDER_SCRIPT_EACH": "1",
                                   "ECCE_LOCAL_DATA": folder},
                              inspect=inspect)
            log = result.log or ""
            got = OVERLAPS.findall(log)
            for line in DRAWN.findall(log):
                print(line[:300])
            print("paneloverlaps MOs / Spin Density / Compute: %s" % got)
            sym.check(len(got) == 3, "three measurements (%d)" % len(got),
                      run_tests._tail(log, 60))
            for (n, pane, content, where), step in zip(
                    got, ("MOs", "Spin Density", "Compute")):
                sym.check(n == "0", "%s: nothing drawn over anything (%s, pane %s,"
                          " content %s)" % (step, n, pane, content))
        finally:
            restorePrefs()
        if sym.failures:
            results.fail("spin-panel-organizer", "%d wrong: %s"
                         % (len(sym.failures), "; ".join(sym.failures)))
    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "organizer"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
