#!/usr/bin/env python3
"""The enlarged phase sketch of the MO diagram (#370), Cr(CO)6 with the Cr
atom picked: each small sketch opens an enlarged one; an oblique (3-D) set
turns, a planar one does not; the picture is not blank, two angles differ for
a turning set; no timer runs once it is closed.

    tests/apps/modiagram_sketch_zoom_test.py

Same isolation as modiagram_panel_test.py.  Exit 77 (skip) without an
install or Xvfb.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps                   # noqa: E402
import isolate                # noqa: E402
import orca_mo_test as base   # noqa: E402
from modiagram_panel_test import makeFrom   # noqa: E402
import xdisplay               # noqa: E402

FIXTURE = os.path.join(os.path.dirname(HERE), "modiagram", "fixtures", "orca-crco6")
TRIED = 6


def text(out, name):
    path = os.path.join(out, name + ".txt")
    return open(path).read() if os.path.exists(path) else ""


def blob(out, name):
    path = os.path.join(out, name + ".png")
    return open(path, "rb").read() if os.path.exists(path) else b""


def varied(data):
    """More than one colour in the picture (PIL if present, else size)."""
    try:
        from PIL import Image
        import io
        img = Image.open(io.BytesIO(data)).convert("RGB")
        return len(set(img.getdata())) > 3
    except ImportError:
        return len(data) > 1500


def main():
    if not os.path.exists(os.path.join(apps.WRAPPERS, "ecce-builder")):
        print("SKIP: no ecce-builder under %s" % apps.WRAPPERS)
        return 77
    if not shutil.which("Xvfb"):
        print("SKIP: no Xvfb")
        return 77
    isolate.apply(apps.INSTALL)
    os.environ["ECCE_NO_REAP"] = "1"
    os.environ["GTK_THEME"] = "Adwaita"
    work = tempfile.mkdtemp(prefix="modiagram-zoom-",
                            dir=os.environ.get("ECCE_REALUSERHOME"))
    data = os.path.join(work, "data")
    os.makedirs(os.path.join(data, "users", "local"))
    os.environ["ECCE_LOCAL_DATA"] = data
    xdisplay.SCREEN = "1366x900x24"
    failures = []

    def check(ok, what):
        print("%s %s" % ("ok   " if ok else "FAIL ", what))
        if not ok:
            failures.append(what)

    with xdisplay.Display() as display:
        subprocess.run([os.path.join(apps.INSTALL, "bin", "ecce-gateway-start")],
                       env=display.env(), timeout=180)
        try:
            url = makeFrom(data, "crco6", FIXTURE)
            out = os.path.join(work, "run")
            scene = "hold 3\nmodiagram hits hits 0\n"
            for n in range(TRIED):
                scene += "modiagram o%d zoom %d\n" % (n, n)
                scene += "modiagram a%d zoomangle 0\nmodiagram p%d zoompng 0\n" % (n, n)
                scene += "modiagram b%d zoomangle 60\nmodiagram q%d zoompng 0\n" % (n, n)
                scene += "modiagram c%d zoom -1\n" % n
            result = base.runBuilder(display, url, out, scene, panel="MO Diagram",
                                     extraEnv={"ECCE_MODIAGRAM_PICK": "Cr1",
                                               # every ligand set, not the Ligand-field view (#162)
                                               "ECCE_MODIAGRAM_LFVIEW": "0"})
            check(not result.crashed, "the Builder did not crash")
            check(not os.path.exists(os.path.join(out, "FAILED")),
                  "the scene ran to the end: %s" % text(out, "FAILED"))
            turning = flat = 0
            for n in range(TRIED):
                opened = text(out, "o%d" % n)
                if "opened" not in opened:
                    continue
                planar = "planar=1" in opened
                check("open=1" in opened, "sketch %d: opened" % n)
                if not planar:
                    check("timer=1" in opened, "sketch %d: a 3-D set starts turning" % n)
                check("timer=0" in text(out, "b%d" % n), "sketch %d: turning stops at a set angle" % n)
                check(varied(blob(out, "p%d" % n)), "sketch %d: the picture is not blank" % n)
                same = blob(out, "p%d" % n) == blob(out, "q%d" % n)
                if planar:
                    flat += 1
                    check(same, "sketch %d: a planar set does not turn" % n)
                else:
                    turning += 1
                    check(not same, "sketch %d: 0 and 60 degrees differ" % n)
                closed = text(out, "c%d" % n)
                check("open=0" in closed and "timer=0" in closed,
                      "sketch %d: closed, no timer running" % n)
            check(turning > 0, "at least one 3-D ligand set had a sketch")
        finally:
            subprocess.run([os.path.join(apps.INSTALL, "bin", "ecce-gateway-stop")],
                           env=display.env(), timeout=120)
    shutil.rmtree(work, ignore_errors=True)
    print("FAILED: " + ", ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
