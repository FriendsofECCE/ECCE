#!/usr/bin/env python3
"""The GROMACS Run control page (#1483) of Optimize, Equilibrate and Dynamics
starts at the top: its first control sits just below the page's top edge,
unscrolled, with no empty band above it, at the window's own size, at a
1366x768 screen and at 1920x1080.

Local data, private X server, the tree's own binaries.  A GROMACS MD study is
made through the class behind the New menu (launchjob gromacsstudy); each task
is opened in its editor through the test hook (ECCE_TEST_MDED), which answers
"page-top" with the y of the first shown control in the page's visible area.

    tests/launch/md_runcontrol_layout_test.py [--build build-cmake] [--keep] [--png DIR]

Exit status 77 (CTest SKIP) without Xvfb or the built binaries.
"""

import argparse
import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tests", "apps"))

import harness  # noqa: E402
from harness import say  # noqa: E402
from gromacs_test import Editor, check, failures  # noqa: E402

GUI = ("mdoptimize", "mddynamics")
# A row of controls with its border; anything lower is an empty band.
TOP_MAX = 40
SIZES = (None, (1366, 740), (1920, 1050))


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", help="the build tree (default: $ECCE_TEST_BUILD, else build-cmake)")
    ap.add_argument("--keep", action="store_true")
    ap.add_argument("--png", help="save the Run control pages here")
    args = ap.parse_args()
    build = harness.buildtree.find(args.build)

    if not shutil.which("Xvfb"):
        harness.skip("Xvfb is not installed")
    harness.prerequisites(build, ())
    for exe in GUI:
        if not os.access(harness.buildtree.exe(os.path.join(build, exe)), os.X_OK):
            harness.buildtree.missing("%s is not built in %s" % (exe, build))
    import xdisplay

    if args.png:
        os.makedirs(args.png, exist_ok=True)
    s = harness.Session(build, "mdrunctl", {}, local=True, keep=args.keep)
    for exe in GUI:
        harness.link(os.path.join(build, exe), os.path.join(s.home, "bin", exe))
    gw = os.path.join(REPO, "packaging", "gateway")
    for name in os.listdir(gw):
        if name.startswith("ecce-"):
            harness.link(os.path.join(gw, name), os.path.join(s.home, "bin", name))
    wrappers = os.path.join(s.state, "wrappers")
    shutil.rmtree(wrappers, ignore_errors=True)
    shutil.copytree(os.path.join(build, "wrappers"), wrappers)
    for entry in os.listdir(wrappers):
        os.chmod(os.path.join(wrappers, entry), 0o755)

    display = None
    try:
        if not s.services(True):
            check(False, "services came up")
            return 1
        display = xdisplay.Display().__enter__()
        cmddir = os.path.join(s.state, "mded")
        os.makedirs(cmddir)
        genv = s.env({"DISPLAY": display.name, "ECCE_TEST_MDED": cmddir,
                      "PATH": wrappers + os.pathsep + s.env()["PATH"]})

        rc, out = s.driver("gromacsstudy", s.userUrl(), "water")
        urls = [l for l in out.splitlines() if l.startswith("file://")]
        if not check(rc == 0 and len(urls) == 4, "a GROMACS study with three tasks: %s"
                     % out.strip().replace("\n", " | ")[:300]):
            return 1
        tasks = (("optimize", "mdoptimize", "MDOptimize", urls[1]),
                 ("equilibrate", "mddynamics", "MDDynamics", urls[2]),
                 ("dynamics", "mddynamics", "MDDynamics", urls[3]))
        for name, binary, app, url in tasks:
            ed = Editor(s, display, genv, wrappers, cmddir, binary, app)
            try:
                if not ed.up():
                    continue
                if not check(ed.cmd("open " + url.rstrip("/") + "/") == "ok", "%s opens" % name):
                    continue
                for size in SIZES:
                    tag = "default" if size is None else "%dx%d" % size
                    if size is not None:
                        ed.cmd("size %d %d" % size)
                    if not check(ed.cmd("tab Run control") == "ok", "%s has a Run control page" % name):
                        break
                    ans = ed.cmd("page-top")
                    m = re.match(r"top=(-?\d+) height=(\d+) scrolled=(\d+)", ans)
                    top, height, scrolled = (int(g) for g in m.groups()) if m else (-1, 0, -1)
                    check(m and scrolled == 0 and 0 <= top <= TOP_MAX and top < height,
                          "%s at %s: the first control is at the top of the Run control "
                          "page (%s; at most %d px down)" % (name, tag, ans, TOP_MAX))
                    if args.png:
                        ed.cmd("snap " + os.path.join(args.png, "%s-%s.png" % (name, tag)))
                check(ed.proc.poll() is None, "%s's editor is still up" % name)
            finally:
                ed.close()
    finally:
        if display is not None:
            display.__exit__(None, None, None)
        s.services(False)
    say("FAIL (%d): %s" % (len(failures), "; ".join(failures)) if failures else "PASS")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
