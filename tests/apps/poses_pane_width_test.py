#!/usr/bin/env python3
"""
The Poses panel must not widen its dock column out of all proportion (#1413).

The shipped acetylcholinesterase + huprine docking example is opened in the
Builder with ECCE_OPEN_PANEL=Poses on a laptop screen (1366x768).  The
Poses pane's table has many columns (thumbnail, rank, score, RMSD,
contacts) and a row of buttons; asking the dock for all of that at once
left the viewer a narrow strip the student had to drag back every time.

The pane's own controls may need more width than it gets -- the table
scrolls sideways -- so what is checked is the share of the window the
column takes and what is left for the viewer, not that nothing is clipped.

Same installed tree, isolation and services as run_tests.py (ECCE_TEST_HOME,
ECCE_TEST_WRAPPERS).  Exit 77 (skip) without an install, Xvfb or the example.
"""

import os
import re
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)

import apps       # noqa: E402
import fixture    # noqa: E402
import run_tests  # noqa: E402
import xdisplay   # noqa: E402
from ecceqm_builder_test import installLocal   # noqa: E402

CALC = os.path.join(REPO, "data", "client", "examples", "docking",
                    "acetylcholinesterase-huprine", "stored", "ache_huprine")
SCREEN = "1366x768x24"
PANEL = "Poses"
MAX_SHARE = 0.45       # of the window's width, the whole dock column
MIN_VIEWER = 0.50      # of the window's width, left for the 3-D viewer

failures = []


def readMetrics(path):
    out = {"panes": {}, "need": {}, "client": None, "viewer": None}
    if not os.path.exists(path):
        return out
    with open(path) as handle:
        for line in handle:
            m = re.match(r'pane "([^"]+)" (-?\d+) (-?\d+) (\d+) (\d+) (\w+) (\w+)'
                         r'(?: need (\d+) have (\d+))?', line)
            if m:
                out["panes"][m.group(1)] = tuple(int(v) for v in m.group(2, 3, 4, 5))
                if m.group(8):
                    out["need"][m.group(1)] = (int(m.group(8)), int(m.group(9)))
            elif line.startswith("client "):
                out["client"] = tuple(int(v) for v in line.split()[1:3])
            elif line.startswith("viewer "):
                out["viewer"] = int(line.split()[1])
    return out


def problemWith(metrics, log):
    if metrics["client"] is None:
        return "no layout metrics written"
    cw = metrics["client"][0]
    pane = metrics["panes"].get(PANEL)
    if pane is None:
        return "no %s pane (%s)" % (PANEL, ", ".join(sorted(metrics["panes"])))
    width = pane[2]
    if width > MAX_SHARE * cw:
        return ("the %s pane is %d px of a %d px window (%.0f%%, over %.0f%%); "
                "its controls ask for %d"
                % (PANEL, width, cw, 100.0 * width / cw, 100 * MAX_SHARE,
                   metrics["need"].get(PANEL, (0, 0))[0]))
    viewer = metrics["viewer"]
    if viewer is not None and viewer < MIN_VIEWER * cw:
        return ("the viewer is %d px of a %d px window (%.0f%%, under %.0f%%)"
                % (viewer, cw, 100.0 * viewer / cw, 100 * MIN_VIEWER))
    return None


def main():
    xdisplay.SCREEN = SCREEN

    def checkApp(display, name, results, verbose=False):
        if not os.path.isdir(CALC):
            results.notes.append("%s is missing; skipped" % CALC)
            return
        folder = os.path.join(fixture.stateDir(), "poses-width-localdata")
        urls = installLocal(folder, {"ache_huprine": CALC})
        os.environ["ECCE_LOCAL_DATA"] = folder
        restorePrefs = fixture.settleUpgradeNotices()
        metricsPath = tempfile.mktemp(prefix="ecce-poses-width-", suffix=".txt")
        try:
            result = apps.run(display, "builder",
                              args=("-context", urls["ache_huprine"]),
                              windowTimeout=120, settle=60,
                              env={"ECCE_OPEN_PANEL": PANEL,
                                   "ECCE_PANEL_METRICS": metricsPath})
        finally:
            restorePrefs()
            os.environ.pop("ECCE_LOCAL_DATA", None)
        metrics = readMetrics(metricsPath)
        try:
            os.unlink(metricsPath)
        except OSError:
            pass
        log = result.log or ""
        if result.crashed:
            problem = "CRASHED (%s)" % result.signalName
        elif not result.sawWindow:
            problem = "no window"
        else:
            problem = problemWith(metrics, log)
        if problem is None:
            pane = metrics["panes"][PANEL]
            print("ok    %s pane %d px of %d, viewer %s (controls ask %d)"
                  % (PANEL, pane[2], metrics["client"][0], metrics["viewer"],
                     metrics["need"].get(PANEL, (0, 0))[0]))
            return
        failures.append(problem)
        print("FAIL  %s\n%s" % (problem, run_tests._tail(log, 15)))
        print("      panes: %s  client: %s"
              % (metrics["panes"], metrics["client"]))
        results.fail("poses-width", problem)

    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "builder"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
