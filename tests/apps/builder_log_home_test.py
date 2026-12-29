#!/usr/bin/env python3
"""Builder: a Log moved away from the bottom can be put back (#1579).

    tests/apps/builder_log_home_test.py         own Xvfb and services

In the one-column layout the Log's place is under the viewer.  Three ways
back, each as the user does it:
  a. a floating Log dropped on the bottom edge docks there without Ctrl
     (its own side, as the right is for the other panels, #1215);
  b. a Log docked on the right: View > Put Log Back;
  c. a floating Log: View > Put Log Back.
Each must leave the Log docked at the bottom, as wide as the viewer.
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps                 # noqa: E402
import fixture              # noqa: E402
import pbc_ux_test          # noqa: E402
from builder_panes_test import run, lines, _Results   # noqa: E402

BOTTOM = 3   # wxAUI_DOCK_BOTTOM
MENU = "menu View|Put Log Back"


def pane(work, name, which):
    """(dir, floating, width) of pane `which` in layout file `name`."""
    for line in lines(work, name):
        m = re.match(r"pane %s dir=(\d+) float=(\d) x=-?\d+ y=-?\d+ w=(\d+)"
                     % re.escape(which), line)
        if m:
            return int(m.group(1)), int(m.group(2)), int(m.group(3))
    return None


def check(display, results):
    url, error = pbc_ux_test.install("loghome-unrun", pbc_ux_test.notRun)
    if error:
        results.fail("builder log home", "cannot install fixture: %s" % error)
        return
    results.checks += 1
    script = ["layout s0",
              # a. dragged back to the bottom edge, no Ctrl
              "dockpane Log float", "hold 1", "dropside dropa bottom noctrl Log",
              "layout a1",
              # b. docked on the right, then the menu
              "dockpane Log right", "hold 1", "layout b0", MENU, "hold 1",
              "layout b1",
              # c. floating, then the menu
              "dockpane Log float", "hold 1", "layout c0", MENU, "hold 1",
              "layout c1"]
    work = run(display, results, "loghome", url, script, "detail")
    problems = []
    start = pane(work, "s0", "Log")
    viewer = pane(work, "s0", "Viewer")
    if not start or not viewer or start[0] != BOTTOM:
        problems.append("no Log at the bottom to start with: %s" % (start,))
    drop = open(os.path.join(work, "dropa.txt")).read().strip() \
        if os.path.exists(os.path.join(work, "dropa.txt")) else ""
    if not drop.startswith("docked=1 floating=0 dir=%d" % BOTTOM):
        problems.append("a. floating Log dropped on the bottom: %r, expected "
                        "docked=1 floating=0 dir=%d" % (drop, BOTTOM))
    for name, label in (("b0", "docked right"), ("c0", "floating")):
        got = pane(work, name, "Log")
        if not got or (got[0] == BOTTOM and got[1] == 0):
            problems.append("%s: the Log was not moved away: %s"
                            % (label, got,))
    for name, label in (("a1", "a. drop"), ("b1", "b. menu after right"),
                        ("c1", "c. menu after floating")):
        got = pane(work, name, "Log")
        if not got:
            problems.append("%s: no Log in the layout" % label)
            continue
        d, fl, w = got
        if d != BOTTOM or fl:
            problems.append("%s: Log dir=%d floating=%d, expected the bottom"
                            % (label, d, fl))
        elif viewer and w < viewer[2]:
            problems.append("%s: Log %d px wide, the viewer %d" % (label, w,
                                                                   viewer[2]))
    for p in problems:
        results.fail("builder log home", p)


def main():
    import isolate
    import xdisplay

    for var in ("ECCE_DATASERVER_PORT", "ECCE_BROKER_PORT"):
        os.environ.pop(var, None)
    os.environ["ECCE_REALUSER"] = fixture.USER
    if not apps.installed("builder"):
        print("SKIP  no installed builder")
        return 77
    settings = isolate.apply(apps.INSTALL)
    isolate.killLeftovers(settings["ECCE_REALUSERHOME"])
    os.environ["ECCE_NO_REAP"] = "1"

    results = _Results()
    xdisplay.SCREEN = "1920x1200x24"
    with xdisplay.Display() as display:
        log = []
        apps.startServices(display, log)
        try:
            if not all(apps.serviceState(display).values()):
                print("FAIL  services did not come up: %s" % log)
                return 1
            fixture.ensureRealUserAccount()
            restore = fixture.settleUpgradeNotices()
            try:
                check(display, results)
            finally:
                restore()
        finally:
            apps.stopServices(display)
    for failure in results.failures:
        print("FAIL  " + failure)
    if not results.failures:
        print("PASS  builder log home")
    return 1 if results.failures else 0


if __name__ == "__main__":
    sys.exit(main())
