#!/usr/bin/env python3
"""
The Calculation Editor's Notes row shows the whole note (#1445).

A long note is set in an editor window of its own and in an Organizer tab, at
GDK_SCALE 1 and 2.  The window, or the pane in the tab, is made wide, then narrow again.  At each width
the text must fit its label, the label its row, the row must end above the
message log, and the sizes must have settled (no layout loop).  With
ECCE_NOTES_PNG_DIR set, photographs are written there.

Same installed tree, isolation and services as run_tests.py.  Exit 77 (skip)
without an install or Xvfb.
"""

import os
import re
import shutil
import sys
import threading

os.environ.setdefault("ECCE_XVFB_SCREEN", "2800x2000x24")   # room at scale 2

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)

import apps       # noqa: E402
import fixture    # noqa: E402
import run_tests  # noqa: E402
import calced_constraints_line_test as line    # noqa: E402
import calced_script_solvation_test as solv    # noqa: E402
import symmetry_find_test as sym               # noqa: E402

NOTE = ("The first sentence of this note says what the state of the "
        "calculation is, and why. The second sentence gives the reason in "
        "more words than fit on one line at any width of the window, so it "
        "has to be wrapped more than once. The third sentence says what to "
        "do next and names the menu entry, which is the part that must "
        "never be cut off: LASTWORD.")
SIZE = re.compile(r"CALCED: notesize window=(\d+),(\d+) text=(\d+),(\d+) "
                  r"label=(\d+),(\d+) row=(\d+),(\d+) rowneed=(\d+) "
                  r"below=(-?\d+) lines=(\d+) whole=(\d)")
# (name, window width); the window cannot get narrower than its controls
WIDTHS = [("first", None), ("wide", 1250), ("narrow", 300), ("middle", 900)]


def steps(shots):
    out = ["wait 9000", "ready", "notetext " + NOTE]
    for name, width in WIDTHS:
        if width:
            out.append("width %d" % width)
        # twice: a row that still changes has not settled
        out += ["wait 2500", "notesize", "wait 1000", "notesize"]
        if shots is not None:
            shot = "notes-%d-%s" % (len(shots), name)
            shots.append(shot)
            out.append("shot " + shot)
    return out + ["quit"]


def judge(label, log):
    got = [tuple(int(n) for n in m) for m in SIZE.findall(log)]
    sym.check(len(got) == 2 * len(WIDTHS), "%s: every width is measured (%d of %d)"
              % (label, len(got), 2 * len(WIDTHS)), run_tests._tail(log, 30))
    if len(got) != 2 * len(WIDTHS):
        return
    lines, rows = {}, {}
    for i, (name, _) in enumerate(WIDTHS):
        a, b = got[2 * i], got[2 * i + 1]
        wx, wy, tx, ty, lx, ly, rx, ry, need, below, count, whole = b
        lines[name], rows[name] = count, rx
        print("      %s %s: window %dx%d, row %dx%d, %d lines"
              % (label, name, wx, wy, rx, ry, count))
        sym.check(whole == 1 and tx <= lx and ty <= ly and ry >= need and below >= 0,
                  "%s, %s: the whole note is visible" % (label, name),
                  "window %dx%d text %dx%d label %dx%d row %dx%d needs %d, "
                  "gap to the log %d" % (wx, wy, tx, ty, lx, ly, rx, ry, need, below))
        sym.check(a == b, "%s, %s: the layout has settled" % (label, name),
                  "%s -> %s" % (a, b))
        # The width given is used: no early line breaks.
        sym.check(count == 1 or tx > 0.75 * lx, "%s, %s: the lines fill the row"
                  % (label, name), "text %d in %d" % (tx, lx))
    sym.check(lines["wide"] < lines["narrow"], "%s: a wider window needs fewer lines"
              % label, str(lines))


def main():
    def checkApp(display, name, results, verbose=False):
        folder = os.path.join(fixture.stateDir(), "notesrow-localdata")
        shutil.rmtree(folder, ignore_errors=True)
        project = os.path.join(folder, "users", "local", "p")
        os.makedirs(project)
        shutil.copy(line.PROJECT_META, os.path.join(project, ".ecce-meta"))
        os.environ["ECCE_LOCAL_DATA"] = folder
        pngDir = os.environ.get("ECCE_NOTES_PNG_DIR")
        restorePrefs = fixture.settleUpgradeNotices()
        stop = threading.Event()
        shots = [] if pngDir else None
        todo = []
        if pngDir:
            os.makedirs(pngDir, exist_ok=True)
            threading.Thread(target=line.photographer, daemon=True,
                             args=(display, pngDir, todo, stop)).start()
        try:
            for scale in ("1", "2"):
                calc = solv.makeCalc(project, "notes" + scale, solv.SOURCE)
                script = steps(shots)
                todo.extend(s.split()[1] for s in script if s.startswith("shot "))
                judge("window, scale " + scale,
                      sym.scripted(display, "calced", "ECCE_CALCED_SCRIPT", script,
                                   "file://" + calc + "/", {"GDK_SCALE": scale}))
                judge("tab, scale " + scale, inTab(display, calc, scale))
        finally:
            stop.set()
            restorePrefs()
            os.environ.pop("ECCE_LOCAL_DATA", None)
        if sym.failures:
            results.fail("calced-notes-row", "%d wrong: %s"
                         % (len(sym.failures), "; ".join(sym.failures)))
    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "calced"] + sys.argv[1:]
    return run_tests.main()


def inTab(display, calc, scale):
    """The same script with the editor as a tab of the Organizer."""
    import one_process_test as op
    import time
    op.setLayout(display, "normal")
    state = fixture.stateDir()
    cmds, script = os.path.join(state, "notes.cmds"), os.path.join(state, "notes.script")
    with open(script, "w") as h:
        h.write("\n".join(steps(None)) + "\n")
    open(cmds, "w").close()

    def inspect(_display):
        with open(cmds, "a") as h:
            h.write("start CalculationEditor file://" + calc + "\n")
        time.sleep(60)

    result = apps.run(display, "organizer", windowTimeout=60, settle=15,
                      env={"ECCE_ONE_PROCESS": "1", "ECCE_TEST_ORGANIZER": cmds,
                           "ECCE_CALCED_SCRIPT": script, "GDK_SCALE": scale,
                           "ECCE_LOCAL_DATA": os.environ["ECCE_LOCAL_DATA"]},
                      inspect=inspect)
    return result.log or ""


if __name__ == "__main__":
    sys.exit(main())
