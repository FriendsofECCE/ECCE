#!/usr/bin/env python3
"""
The Density Map panel of a long molecule in the Builder (#1433).

Dodecahexaene in a 400 x 500 picture of the panel: the frame is upright and
covers at least half of it, before and after a zoom about an atom and a pan;
the zoomed window keeps the shape of the whole one, and Reset brings that back.
The drawing itself is checked in tests/builder/densitymap_long_test.py.

ECCE_DMLONG_PNG=<dir> also copies the pictures there.  Same installed tree and
isolation as densitymap_fill_test.py.  Exit 77 (skip) without an install or Xvfb.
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
from ecceqm_builder_test import installLocal   # noqa: E402

LONG = os.path.join(REPO, "tests", "builder", "long-fixtures", "polyene")
SCENE = """densitymap whole 400 500 0 alpha 0
dmzoom 2 @6
dmpng zoomed 400 500
dmpan 1 0.5
dmpng panned 400 500
dmzoomreset
dmpng reset 400 500
hold 1
"""


def frame(path):
    """The map's frame (its line colour) as x, y, width, height."""
    from PIL import Image
    import numpy as np
    im = np.asarray(Image.open(path).convert("RGB"))
    line = (im == 120).all(axis=2)
    xs = np.where(line.sum(axis=0) > 100)[0]
    ys = np.where(line.sum(axis=1) > 100)[0]
    if len(xs) < 2 or len(ys) < 2:
        return 0, 0, 0, 0
    return int(xs[0]), int(ys[0]), int(xs[-1] - xs[0]), int(ys[-1] - ys[0])


def judge(out, log):
    problems = []
    frames = {}
    for name in ("whole", "zoomed", "panned", "reset"):
        path = os.path.join(out, name + ".png")
        if not os.path.exists(path):
            return ["no picture " + name]
        x, y, w, h = frames[name] = frame(path)
        print("  %s: frame %dx%d, %.0f %% of the panel" % (name, w, h, w * h / 2000.0))
        if w * h < 0.5 * 400 * 500 or h <= w:
            problems.append("%s: frame %dx%d" % (name, w, h))
    if len(set(f[2:] for f in frames.values())) != 1:
        problems.append("the frame changes size with the zoom: %s" % frames)
    windows = [(int(z), [float(v) for v in rest.split()])
               for z, rest in re.findall(r"^zoom (\d) window (.*)$", log, re.M)]
    whole = [w for z, w in windows if not z]
    zoomed = [w for z, w in windows if z]
    if not whole or not zoomed:
        return problems + ["no window reported: %s" % windows]
    size = lambda w: (w[1] - w[0], w[3] - w[2])   # noqa: E731
    a, b = size(whole[0]), size(zoomed[0])
    if abs(a[0] / b[0] - 2) > 0.05 or abs(a[1] / b[1] - 2) > 0.05:
        problems.append("zoom x2 went from %s to %s A" % (a, b))
    if whole[-1] != whole[0]:
        problems.append("reset gives %s, not %s" % (whole[-1], whole[0]))
    return problems


def main():
    def checkApp(display, name, results, verbose=False):
        folder = os.path.join(fixture.stateDir(), "dmlong-localdata")
        urls = installLocal(folder, {"polyene": LONG})
        os.environ["ECCE_LOCAL_DATA"] = folder
        restore = fixture.settleUpgradeNotices()
        try:
            out = os.path.join(folder, "shots")
            os.makedirs(out, exist_ok=True)
            scene = os.path.join(folder, "scene")
            with open(scene, "w") as h:
                h.write(SCENE)
            result = apps.run(display, "builder", args=("-context", urls["polyene"]),
                              windowTimeout=240, settle=300,
                              env={"ECCE_PANEL_FULLSCREEN": "1",
                                   "ECCE_VIEWER_SCENE": scene,
                                   "ECCE_VIEWER_SCENE_OUT": out})
            problems = judge(out, result.log or "")
            if problems:
                print(run_tests._tail(result.log or "", 40))
            pngdir = os.environ.get("ECCE_DMLONG_PNG")
            if pngdir:
                shutil.copytree(out, pngdir, dirs_exist_ok=True)
            print("%s  density map of a long molecule in the panel" % ("FAIL" if problems else "ok  "))
            if problems:
                results.fail("densitymap_long_panel", "; ".join(problems))
        finally:
            restore()
            os.environ.pop("ECCE_LOCAL_DATA", None)

    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "builder"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
