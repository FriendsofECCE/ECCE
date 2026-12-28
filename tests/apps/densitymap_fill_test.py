#!/usr/bin/env python3
"""
Density Map "Fill" tick (#1077), headless: dmfill on|off with dmpng.

  an orbital with both signs: blue and orange areas appear with Fill, not
  without; a pixel just inside the frame, far from the molecule, stays white
  a total density gets viridis colours with Fill and none without
  Fill defaults to off and is reported by dmstate

    ECCE_DMFILL_PNG=<dir>   also copy the pictures there

Same installed tree and isolation as densityprofile_pick_test.py
(ECCE_TEST_HOME, ECCE_TEST_WRAPPERS).  Exit 77 (skip) without an install or Xvfb.
"""

import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)

import apps       # noqa: E402
import fixture    # noqa: E402
import run_tests  # noqa: E402
import xdisplay   # noqa: E402
from ecceqm_builder_test import installLocal   # noqa: E402

EX = os.path.join(REPO, "data", "client", "examples", "genchem",
                  "molecular-orbitals-of-diatomics", "ecceqm-HF", "stored")
HF = os.path.join(EX, [x for x in os.listdir(EX) if os.path.isdir(os.path.join(EX, x))][0])
WATER = os.path.join(REPO, "data", "client", "examples", "genchem", "vsepr",
                     "ecceqm-H2O", "stored", "H2O")

SCENE = """densitymap {t}-pi-off 800 600 4 alpha 0
dmstate
dmfill on
dmpng {t}-pi-on 800 600
dmstate
densitymap {t}-tot-on 800 600 0 alpha 0
dmfill off
dmpng {t}-tot-off 800 600
dmstate
dmstate
dmcollapse 0
dmlayout 400
dmcollapse 1
dmlayout 400
dmcollapse 0
dmoffset 0.5
dmstate
dmreset
dmstate
dmshow 1
dmplane 0
dmstep 4
dmstate
dmstep 5
dmstate
dmplane 2
dmstate
dmstep 4
dmstate
hold 1
"""

NODAL_SCENE = """densitymap {t}-1b1 800 600 5 alpha 0
dmstate
dmperp
dmstate
hold 1
"""


def counts(path):
    from PIL import Image
    import numpy as np
    im = np.asarray(Image.open(path).convert("RGB")).astype(int)
    r, g, b = im[..., 0], im[..., 1], im[..., 2]
    #  Frame is x 62.., y 34..; the legend colour bar is right of it, so look at the plot only.
    r, g, b = r[34:540, 62:560], g[34:540, 62:560], b[34:540, 62:560]
    blue = ((b - r > 60) & (b > 120)).sum()
    orange = ((r - b > 80) & (r > 150) & (g > 60)).sum()
    viridis = ((abs(r - 33) < 45) & (abs(g - 145) < 45) & (abs(b - 140) < 45)).sum()
    return int(blue), int(orange), int(viridis), tuple(im[38, 66])


def check(out, t, log):
    p = []
    fills = [l.split()[1] for l in log.splitlines() if l.startswith("fill ")]
    runs = [f for i, f in enumerate(fills) if i == 0 or f != fills[i - 1]]   # every dm command prints the state
    if runs != ["0", "1", "0"]:
        p.append("dmstate fill values %s, wanted 0 1 0" % runs)
    off = counts(os.path.join(out, t + "-pi-off.png"))
    on = counts(os.path.join(out, t + "-pi-on.png"))
    if on[0] < 3000 or on[1] < 3000:
        p.append("orbital with Fill: blue %d orange %d pixels" % on[:2])
    #  Without Fill only the coloured contour lines are left: some 1500
    #  pixels for six levels a sign, against some 20 000 for the filled lobes.
    if off[0] > on[0] / 4 or off[1] > on[1] / 4:
        p.append("orbital without Fill: blue %d orange %d pixels (with Fill %d %d)"
                 % (off[0], off[1], on[0], on[1]))
    if on[3] != (255, 255, 255):
        p.append("far from the molecule is %s, not white" % (on[3],))
    tot_on = counts(os.path.join(out, t + "-tot-on.png"))
    tot_off = counts(os.path.join(out, t + "-tot-off.png"))
    if tot_on[2] < 3000 or tot_off[2] > 3000:
        p.append("total density viridis pixels: fill %d, no fill %d" % (tot_on[2], tot_off[2]))
    if tot_on[3] != (255, 255, 255):
        p.append("total density far corner is %s, not white" % (tot_on[3],))
    p += checkLayout(log)
    p += checkPiPair(log)
    return p


def orbitalStates(log, wanted):
    """(button shown, largest |value|) of the last `wanted` dmstate reports."""
    # Every dm command prints the state; only the dmstate reports count here.
    states = [c for c in log.split("DENSITYMAP: ") if c.startswith("dmstate\n")]
    got = [m.groups() for m in (re.search(r"^perpbutton (\d)\n.*?^range (\S+) (\S+)", c,
                                          re.M | re.S) for c in states[-wanted:]) if m]
    return [(g[0] == "1", max(abs(float(g[1])), abs(float(g[2])))) for g in got]


def checkPiPair(log):
    """The pi pair of HF: its orientation about the axis is arbitrary, so
    neither need vanish, but turning the plane 90 degrees exchanges the two."""
    got = orbitalStates(log, 4)
    if len(got) != 4:
        return ["%d orbital states, wanted 4" % len(got)]
    p = []
    # order: MO4 plane0, MO5 plane0, MO5 plane2, MO4 plane2
    (_, a0), (_, b0), (_, b2), (_, a2) = got
    if abs(a0 - b2) > 0.05 or abs(b0 - a2) > 0.05 or abs(a0 - b0) < 0.1:
        p.append("turning the plane 90 degrees does not exchange the pi pair: %s" % got)
    defining = re.findall(r"^defining(.*)$", log, re.M)
    if not any(len(d.split()) == 2 for d in defining):
        p.append("the two atoms of the plane through A-B are not marked as defining it: %s" % defining[-4:])
    return p


def checkNodal(log):
    """Water's HOMO (1b1) is zero in the molecular plane: the message and the
    button appear there, and the button leads to a plane where it is not."""
    got = orbitalStates(log, 2)
    p = []
    if len(got) != 2 or not got[0][0] or got[0][1] > 1e-6:
        p.append("water 1b1 in the molecular plane: %s, wanted zero and the button" % got[:1])
    if len(got) != 2 or got[1][0] or got[1][1] < 0.1:
        p.append("water 1b1 after the button: %s, wanted an orbital and no button" % got[1:])
    if "has a nodal plane here" not in log:
        p.append("no nodal-plane message")
    return p


def checkLayout(log):
    """#1081: Options and the one Reset on the MO row at 400 px, no Offset row
    with Options closed; Reset greyed at the defaults, live after an offset."""
    p = []
    chunks = log.split("DENSITYMAP layout\n")[1:]
    if len(chunks) != 2:
        return ["%d dmlayout reports, wanted 2" % len(chunks)]
    for name, c in (("open", chunks[0]), ("closed", chunks[1])):
        if "layout ok" not in c:
            p.append("layout %s: clipped" % name)
        if "optionsrow mo" not in c or "resetrow mo" not in c:
            p.append("layout %s: Options/Reset not on the MO row" % name)
    if "offsetrow shown" not in chunks[0]:
        p.append("Options open: no Offset row")
    if "offsetrow hidden" not in chunks[1]:
        p.append("Options closed: Offset row shown")
    resets = re.findall(r"^resetbutton (\d)", log, re.M)
    offs = re.findall(r"^offset (-?[\d.]+)", log, re.M)
    if resets[:1] != ["0"] or "1" not in resets or resets[-1] != "0":
        p.append("Reset button states %s, wanted 0 .. 1 .. 0" % resets)
    if offs[-1:] != ["0.000"]:
        p.append("offset after Reset is %s" % offs[-1:])
    return p


def main():
    pngdir = os.environ.get("ECCE_DMFILL_PNG")

    def checkApp(display, name, results, verbose=False):
        folder = os.path.join(fixture.stateDir(), "dmfill-localdata")
        urls = installLocal(folder, {"hf": HF, "h2o": WATER})
        os.environ["ECCE_LOCAL_DATA"] = folder
        restore = fixture.settleUpgradeNotices()
        try:
            t = "dmf"
            out = os.path.join(folder, "shots")
            os.makedirs(out, exist_ok=True)
            scene = os.path.join(folder, "scene")
            with open(scene, "w") as h:
                h.write(SCENE.format(t=t))
            result = apps.run(display, "builder", args=("-context", urls["hf"]),
                              windowTimeout=240, settle=300,
                              env={"ECCE_PANEL_FULLSCREEN": "1",
                                   "ECCE_VIEWER_SCENE": scene,
                                   "ECCE_VIEWER_SCENE_OUT": out})
            problems = check(out, t, result.log or "")
            with open(scene, "w") as h:
                h.write(NODAL_SCENE.format(t=t))
            result = apps.run(display, "builder", args=("-context", urls["h2o"]),
                              windowTimeout=240, settle=300,
                              env={"ECCE_PANEL_FULLSCREEN": "1",
                                   "ECCE_VIEWER_SCENE": scene,
                                   "ECCE_VIEWER_SCENE_OUT": out})
            problems += checkNodal(result.log or "")
            if pngdir:
                os.makedirs(pngdir, exist_ok=True)
                for png in os.listdir(out):
                    if png.startswith(t):
                        shutil.copy(os.path.join(out, png), pngdir)
            print("%s  densitymap fill%s" % ("ok  " if not problems else "FAIL",
                                             "" if not problems else ": " + "; ".join(problems)))
            if problems:
                results.fail("densitymap_fill", "; ".join(problems))
        finally:
            restore()
            os.environ.pop("ECCE_LOCAL_DATA", None)

    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "builder"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
