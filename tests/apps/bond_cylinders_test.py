#!/usr/bin/env python3
"""Wireframe bonds stay visible on the viewer's background (#1553).

    tests/apps/bond_cylinders_test.py              triplet CH2 (fixture)
    tests/apps/bond_cylinders_test.py --keep DIR   also keep the pictures

Wireframe lines are unlit and drawn half in each atom's colour, so on the
white background the white hydrogen halves vanished and triplet CH2 showed
two grey stubs at the carbon (Ball And Wireframe, the old default style a
saved preference keeps).  The Builder's own canvas, white background, seen
down z (the H-C-H line runs up the picture): the drawn extent of the
Wireframe picture must be at least 75 % of the Stick picture's (whose rods
end in caps of the stick radius); with only the carbon halves it is half.
Same installed tree and isolation as run_tests.py.  Exit 77 (skip) without
an install or Xvfb.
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

CALC = os.path.join(REPO, "tests", "apps", "fixtures", "ecceqm-ch2-triplet",
                    "CH2_triplet")
SCENE = """\
background 1 1 1
style Stick
snap stick
style Wireframe
snap wire
"""


def ppm(path):
    with open(path, "rb") as handle:
        data = handle.read()
    m = re.match(rb"P6\s+(\d+)\s+(\d+)\s+255\s", data)
    if not m:
        raise AssertionError("not a PPM: " + path)
    return int(m.group(1)), int(m.group(2)), data[m.end():]


def drawnRows(image):
    """The first and last row holding a non-white pixel in the middle
    third of the picture's width (the corner texts lie outside it)."""
    w, h, data = image
    rows = []
    for y in range(h):
        line = data[(y * w + w // 3) * 3:(y * w + 2 * w // 3) * 3]
        if any(v < 200 for v in line):
            rows.append(y)
    return (rows[0], rows[-1]) if rows else None


def main():
    keep = None
    if "--keep" in sys.argv:
        i = sys.argv.index("--keep")
        keep = sys.argv[i + 1]
        del sys.argv[i:i + 2]

    def checkApp(display, name, results, verbose=False):
        folder = os.path.join(fixture.stateDir(), "bondcyl-localdata")
        urls = installLocal(folder, {"CH2_triplet": CALC})
        os.environ["ECCE_LOCAL_DATA"] = folder
        restore = fixture.settleUpgradeNotices()
        try:
            out = os.path.join(folder, "out")
            os.makedirs(out, exist_ok=True)
            scene = os.path.join(folder, "scene")
            with open(scene, "w") as h:
                h.write(SCENE)
            result = apps.run(display, "builder", args=("-context", urls["CH2_triplet"]),
                              windowTimeout=120, settle=180,
                              env={"ECCE_VIEWER_SCENE": scene,
                                   "ECCE_VIEWER_SCENE_OUT": out,
                                   # the Builder's own canvas and background
                                   "ECCE_VIEWER_SCENE_HOLD": "1"})
            if keep:
                os.makedirs(keep, exist_ok=True)
                for f in os.listdir(out):
                    shutil.copy(os.path.join(out, f), keep)
            try:
                stick = drawnRows(ppm(os.path.join(out, "stick.ppm")))
                wire = drawnRows(ppm(os.path.join(out, "wire.ppm")))
            except (OSError, AssertionError) as e:
                results.fail("bondcylinders", "no picture (%s)%s" % (
                    e, " (crashed)" if result.crashed else ""))
                return
            if not stick or not wire:
                results.fail("bondcylinders", "empty picture: stick %s wire %s" % (stick, wire))
                return
            ratio = (wire[1] - wire[0] + 1) / float(stick[1] - stick[0] + 1)
            print("    stick rows %d-%d, wireframe rows %d-%d: %.2f"
                  % (stick[0], stick[1], wire[0], wire[1], ratio))
            if ratio < 0.75:
                results.fail("bondcylinders", "wireframe C-H bonds drawn only %.0f %% "
                             "of their length on white" % (100 * ratio))
        finally:
            restore()
            os.environ.pop("ECCE_LOCAL_DATA", None)
    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "builder"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
