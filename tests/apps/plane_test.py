#!/usr/bin/env python3
"""The lattice-plane tool of the Periodic Builder panel (#992).

    tests/apps/plane_test.py [--build build-cmake] [--png DIR] [--keep]

SrTiO3 (a = 3.905 A) is imported and planes are added through the Builder
script command "plane", which reports what is drawn and what a render
traversal reaches: (1 1 1) with d = a/sqrt3, the family of (1 0 0) (two
faces), (-1 1 0) and (2 1 1), then a fifth is refused (four at most).
Removing one takes its polygons away, closing the panel ("plane show 0")
hides them all and opening it brings them back, "plane clear" removes
the rest. The pictures must hold the magenta of the first plane while it
is drawn and none afterwards. "Show plane" adds the reflection's plane, from
Tools > Diffraction and from a calculation's Diffraction pane. Exit status 77 (skip) without Xvfb, import,
python3-pil or the built binaries.
"""

import argparse
import math
import os
import re
import shutil
import time
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tests"))
sys.path.insert(0, os.path.join(REPO, "tests", "launch"))

import buildtree  # noqa: E402
import builder_overlay_test as bo  # noqa: E402
import harness  # noqa: E402
import packing_cells_test as pc  # noqa: E402
from harness import say  # noqa: E402

GUI = ("builder", "organizer")
SRTIO3 = os.path.join(REPO, "tests", "fixtures", "cif", "srtio3.cif")
NACL = os.path.join(REPO, "data", "client", "examples", "genchem", "diffraction",
                    "qe-nacl_powder", "nacl_powder.pwout")
A = 3.905


def states(text):
    """(planes, polygons, visible, faces) per "plane ..." command."""
    out = []
    pat = re.compile(r"BUILDER: planes=(\d+) polygons=(\d+) visible=(\d+)\s*\n"
                     r"[^\n]*BUILDER: planescene faces=(\d+)")
    for m in pat.finditer(text):
        out.append(tuple(int(x) for x in m.groups()))
    return out


def magenta(path):
    """Pixels of the first plane's colour (blended with the background) in the
    drawing; the buttons under it have a similar purple."""
    from PIL import Image
    import numpy
    image = Image.open(path).convert("RGB")
    px = numpy.asarray(image.crop(bo.viewerBox(image))).astype(int)
    r, g, b = px[..., 0], px[..., 1], px[..., 2]
    return int(((r > 90) & (b > 90) & (g < 0.6 * r) & (abs(r - b) < 0.35 * r)).sum())


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    buildtree.add_argument(ap)
    ap.add_argument("--png")
    ap.add_argument("--keep", action="store_true")
    args = ap.parse_args()
    build = buildtree.find(args.build)
    for tool in ("Xvfb", "import"):
        if not shutil.which(tool, path=os.environ.get("PATH", "") + os.pathsep + "/usr/sbin"):
            harness.skip("%s is not installed" % tool)
    try:
        from PIL import Image  # noqa: F401
        import numpy  # noqa: F401
    except ImportError:
        harness.skip("python3-pil and numpy are needed")
    harness.prerequisites(build, ())
    for exe in GUI:
        if not os.access(buildtree.exe(os.path.join(build, exe)), os.X_OK):
            buildtree.missing("%s is not built in %s" % (exe, build))
    import xdisplay

    s = harness.Session(build, "planes", {}, local=True, keep=args.keep)
    png = args.png or os.path.join(s.state, "png")
    os.makedirs(png, exist_ok=True)
    for exe in GUI:
        harness.link(os.path.join(build, exe), os.path.join(s.home, "bin", exe))
    wrappers = os.path.join(s.state, "wrappers")
    shutil.rmtree(wrappers, ignore_errors=True)
    shutil.copytree(os.path.join(build, "wrappers"), wrappers)
    for entry in os.listdir(wrappers):
        os.chmod(os.path.join(wrappers, entry), 0o755)
    display = None
    #  Blended faces, as on hardware: peeling under llvmpipe is too slow.
    extra = {"ECCE_PANEL_MODE": "detail", "ECCE_TEST_XYZ_UNITS": "angstrom",
             "ECCE_GL_PATH": "hardware", "ECCE_TRANSPARENCY_FALLBACK_MS": "0"}
    try:
        if not s.services(True):
            bo.check(False, "services came up")
            return 1
        xdisplay.SCREEN = "1366x768x24"
        display = xdisplay.Display().__enter__()
        env = s.env({"DISPLAY": display.name, "GTK_THEME": "Adwaita",
                     "PATH": wrappers + os.pathsep + s.env()["PATH"]})
        shot = ["viewall", "wait 800"]
        lines = ["wait 3000", "import " + SRTIO3, "wait 2500",
                 "pbc center off", "pbc showlattice on",
                 "panel Periodic Builder", "wait 1500", "plane info",
                 "plane add 1 1 1", "plane add 1 0 0 family",
                 "plane add -1 1 0", "plane add 2 1 1", "plane add 0 1 1"] \
            + shot + ["shot with", "plane remove 2", "plane show 0", "wait 500"] \
            + ["shot hidden", "plane show 1", "plane clear", "wait 500"] \
            + ["shot cleared", "panel Periodic Builder", "wait 500",
               "diffractionplane 2 1 0",
               "wait 500", "plane info", "quit"]
        text, taken = bo.runScript(s, display, env, wrappers, [], lines, png,
                                   "planes", extra)
        fails = [l for l in text.splitlines()
                 if "ECCE_BUILDER_SCRIPT" in l and ("FAIL" in l or "unknown" in l)
                 and "plane add 0 1 1" not in l]
        bo.check(not fails, "every script line ran %s" % (fails,))
        st = states(text)
        want = [(0, 0, 1, 0), (1, 1, 1, 1), (2, 3, 1, 3), (3, 4, 1, 4), (4, 5, 1, 5),
                (4, 5, 1, 5), (3, 3, 1, 3), (3, 0, 0, 0), (3, 3, 1, 3), (0, 0, 1, 0)]
        bo.check(st[:len(want)] == want,
                 "planes, polygons, visible, polygons in the scene per step: %s" % (st,))
        bo.check(len(st) > len(want) and st[len(want)][0] == 1,
                 "Show plane in the Diffraction window added its plane: %s" % (st[len(want):],))
        d = A / math.sqrt(3.0)
        bo.check(re.search(r"plane \(1 1 1\)  d = %.4f" % d, text) is not None,
                 "d(111) = a/sqrt3 = %.4f A is in the text" % d)
        bo.check("(1 0 0) family" in text, "the family is named in the text")
        bo.check("plane add 0 1 1: FAIL" in text, "a fifth plane is refused")
        n = {k: magenta(taken[k]) for k in ("with", "hidden", "cleared") if k in taken}
        bo.check(len(n) == 3 and n["with"] > 200 and n["hidden"] < 20 and n["cleared"] < 20,
                 "the picture holds the first plane's colour only while it is drawn: %s" % (n,))

        #  A calculation: the Diffraction pane is on the Properties tab and the
        #  Periodic Builder, which holds the planes, is not open.
        url = pc.importExample(s, env, wrappers, NACL)
        if bo.check(bool(url), "the NaCl example imports"):
            lines = ["wait 3000", "list Diffraction", "wait 1500", "xrd wait",
                     "xrd reflection 2 0 0", "xrd show-plane", "wait 800",
                     "viewall", "wait 800", "shot calc", "plane info",
                     "list Diffraction", "wait 800", "xrd reflection 1 1 1",
                     "xrd show-plane", "wait 800", "plane info", "quit"]
            text, taken = bo.runScript(s, display, env, wrappers, ["-context", url],
                                       lines, png, "calcplane", extra)
            st = states(text)
            bo.check([x[0] for x in st] == [1, 2]
                     and all(x[2] == 1 and x[1] == x[3] >= x[0] for x in st),
                     "Show plane in a calculation draws the plane, and keeps it "
                     "for the next one: %s" % (st,))
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()
    say("FAILED: " + "; ".join(bo.failures) if bo.failures else "PASSED")
    return 1 if bo.failures else 0


if __name__ == "__main__":
    sys.exit(main())
