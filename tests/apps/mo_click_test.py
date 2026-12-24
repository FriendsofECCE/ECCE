#!/usr/bin/env python3
"""A row click in the MOs panel draws the orbital, headless (#1218).

CH2 triplet (results.h5, alpha and beta: computed in the background) and an
ORCA water without results.h5 (drawn directly):

  * a click draws that orbital, with no Compute button in the panel;
  * clicks without a pause, and a click while another orbital is still being
    computed, end with the last one drawn;
  * a slow orbital shows the progress bar;
  * Show surface unticked: a click selects and draws nothing; ticked again,
    the selected orbital is drawn;
  * the Surfaces entry has its Compute button;
  * closing the window while an orbital is being computed does not crash.

Exit 77 (skip) without an install or Xvfb.
"""
import math
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps       # noqa: E402
import fixture    # noqa: E402
import isolate    # noqa: E402
import xdisplay   # noqa: E402
from ecceqm_builder_test import installLocal   # noqa: E402
from opdos_panel_test import CH2   # noqa: E402

WATER = os.path.join(HERE, "fixtures", "calc-orca-water-ccpvdz")
SLOW = {"ECCE_TEST_MO_PLANE_MS": "40", "ECCE_FIELD_THREADS": "1"}

STEPS = """motable opened
mosurf opened2
moclick 4
mowait done
mosurf click
mogrid clickgrid
moclick 1 2 3 5 2
mowait done
mosurf fast
moshow 0
mosurf hidden
moclick 3
mowait done
mosurf unticked
moshow 1
mowait done
mosurf ticked
motable drawn
"""
SURFACES = """mofield Density
mosurf surfaces
"""
SLOWSTEPS = """moclick 4
mowait running
moclick 3
mowait progress
mosurf busy
moclick 5
mowait done
mosurf last
"""
CLOSE = """moclick 4
mowait running
"""

failures = []


def check(ok, what, detail=""):
    print("%s  %s%s" % ("ok  " if ok else "FAIL", what,
                        "" if ok else ": " + str(detail)))
    if not ok:
        failures.append(what)


def state(out, name):
    path = os.path.join(out, name + ".txt")
    if not os.path.exists(path):
        return {}
    return dict((l.split(" ", 1) + [""])[:2]
                for l in open(path).read().splitlines() if l)


def scene(display, folder, url, name, text, env=None):
    out = os.path.join(folder, name)
    os.makedirs(out, exist_ok=True)
    script = os.path.join(out, "scene")
    with open(script, "w") as handle:
        handle.write(text)
    result = apps.run(display, "builder", args=("-context", url),
                      windowTimeout=240, settle=240,
                      env=dict(env or {}, ECCE_OPEN_PANEL="MOs",
                               ECCE_VIEWER_SCENE=script,
                               ECCE_VIEWER_SCENE_OUT=out,
                               ECCE_TEST_DIALOG_CLOSE="1"))
    failed = os.path.join(out, "FAILED")
    check(not result.crashed, name + ": the Builder did not crash",
          (result.log or "")[-1500:])
    check(not os.path.exists(failed), name + ": the scene ran to its end",
          open(failed).read() if os.path.exists(failed) else "")
    return out


def drawn(out, name, mo, what):
    st = state(out, name)
    key = "MO alpha %d" % mo
    check(st.get("orbital") == key and st.get("selected") == key and
          int(st.get("surface_nodes", 0)) > 0 and
          st.get("surface_visible") == "1", what, st)
    return st


def steps(display, folder, url, name, background):
    out = scene(display, folder, url, name,
                STEPS + (SURFACES if background else ""))
    opened = os.path.join(out, "opened.txt")
    table = open(opened).read().splitlines() if os.path.exists(opened) else []
    row = int(state(out, "opened").get("selectedRow", -1))
    check("named HOMO %d" % row in table and "named LUMO %d" % (row - 1) in table,
          name + ": HOMO (selected) and LUMO are named", table[-12:])
    st = state(out, "opened2")
    check(st.get("fieldNote") == "Click an orbital to draw it." and
          st.get("fieldNoteShown") == "1",
          name + ": the panel says to click an orbital", st)
    iso = state(out, "drawn").get("isoText", "").split()
    check(len(iso) == 2 and 0 < float(iso[0]) < 1 and
          abs(math.log10(float(iso[0])) - float(iso[1])) < 1e-4,
          name + ": the isovalue is shown as a number", iso)
    check(state(out, "ticked").get("fieldNote", "") == "",
          name + ": the line is gone once an orbital is drawn")
    st = drawn(out, "click", 4, name + ": a click draws orbital 4")
    check(st.get("compute_button") == "0" and
          st.get("toggle") == "Show surface",
          name + ": no Compute button, box named Show surface", st)
    check((int(st.get("background", 0)) > 0) == background,
          name + ": computed %s" % ("in the background" if background
                                    else "directly"), st)
    grid = state(out, "clickgrid")
    check(bool(grid), name + ": the grid is reported", grid)
    before = int(st.get("draws", 0))
    st = drawn(out, "fast", 2, name + ": five fast clicks end with the last")
    check(int(st.get("draws", 0)) == before + 1,
          name + ": the four left behind were not drawn", st)
    drawnSoFar = st.get("draws")
    st = state(out, "hidden")
    check(st.get("surface_visible") == "0" and
          st.get("orbital") == "MO alpha 2",
          name + ": unticked hides the surface and keeps it", st)
    st = state(out, "unticked")
    check(st.get("selected") == "MO alpha 3" and
          st.get("surface_visible") == "0" and
          st.get("draws") == drawnSoFar,
          name + ": unticked, a click selects and draws nothing", st)
    drawn(out, "ticked", 3, name + ": ticked again, the selected is drawn")
    return out


def main():
    if not os.path.exists(os.path.join(apps.WRAPPERS, "ecce-builder")):
        print("SKIP: no ecce-builder under %s" % apps.WRAPPERS)
        return 77
    if not shutil.which("Xvfb"):
        print("SKIP: no Xvfb")
        return 77
    try:
        print(isolate.describe(isolate.apply(apps.INSTALL)))
    except isolate.IsolationError as exc:
        print("refusing to run: %s" % exc)
        return 1
    os.environ["ECCE_NO_REAP"] = "1"
    folder = os.path.join(fixture.stateDir(), "mo-click")
    urls = installLocal(folder, {"ch2": CH2, "water": WATER})
    os.environ["ECCE_LOCAL_DATA"] = folder
    restore = fixture.settleUpgradeNotices()
    try:
        with xdisplay.Display() as display:
            steps(display, folder, urls["ch2"], "ch2", True)
            st = state(os.path.join(folder, "ch2"), "surfaces")
            check(st.get("compute_button") == "1",
                  "the Surfaces entry has a Compute button", st)
            steps(display, folder, urls["water"], "water", False)
            out = scene(display, folder, urls["ch2"], "slow", SLOWSTEPS, SLOW)
            st = state(out, "busy")
            check(st.get("progress") == "1" and
                  st.get("selected") == "MO alpha 3",
                  "a slow orbital shows the progress bar", st)
            st = drawn(out, "last", 5, "a click during a compute wins")
            check(st.get("draws") == "1" and st.get("progress") == "0",
                  "the two left behind were not drawn", st)
            scene(display, folder, urls["ch2"], "close", CLOSE, SLOW)
    finally:
        restore()
    print("FAILED: " + ", ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
