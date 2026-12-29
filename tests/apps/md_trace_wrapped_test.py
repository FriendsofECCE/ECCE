#!/usr/bin/env python3
"""Geometry Trace draws the atoms of a periodic MD run inside its box (#1562).

    tests/apps/md_trace_wrapped_test.py [--build build-cmake]

The ECCE-MD argon_gas example stores unwrapped frames (an atom's path goes on
through the box wall).  The Builder must draw every frame with all atoms in the
cell; "gtunwrapped on" shows the stored positions again, "off" wraps again.
Exit status 77 (skip) without Xvfb or binaries.
"""
import argparse
import os
import re
import shutil
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tests", "launch"))
sys.path.insert(0, os.path.join(REPO, "tests", "parsers"))

import builder_overlay_test as bo  # noqa: E402
import energies_groups_test as eg  # noqa: E402
import harness  # noqa: E402
from harness import say  # noqa: E402

check = bo.check
STORED = os.path.join(REPO, "data", "client", "examples", "genchem", "gases-liquids-solids",
                      "eccemd-argon_gas", "stored")


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", default=os.path.join(REPO, "build-cmake"))
    ap.add_argument("--keep", action="store_true")
    args = ap.parse_args()
    build = os.path.abspath(args.build)
    if not shutil.which("Xvfb"):
        harness.skip("Xvfb is not installed")
    harness.prerequisites(build, ())
    for exe in bo.GUI:
        if not os.access(os.path.join(build, exe), os.X_OK):
            harness.skip("%s is not built in %s" % (exe, build))
    import xdisplay

    work = tempfile.mkdtemp(prefix="mdwrapped-")
    s = harness.Session(build, "mdwrapped", {}, local=True, keep=args.keep)
    for exe in bo.GUI:
        harness.link(os.path.join(build, exe), os.path.join(s.home, "bin", exe))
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
        xdisplay.SCREEN = "1500x950x24"
        display = xdisplay.Display().__enter__()
        env = s.env({"DISPLAY": display.name, "GTK_THEME": "Adwaita",
                     "PATH": wrappers + os.pathsep + s.env()["PATH"]})
        url = eg.install(s, "argon_gas", STORED)
        scene = os.path.join(work, "scene")
        frames = (0, 14, 25)
        lines = ["gtfocus"]
        for f in frames:
            lines += ["gtframe %d" % f, "gtinview"]
        lines += ["gtunwrapped on", "gtframe 14", "gtinview",
                  "gtunwrapped off", "gtframe 14", "gtinview", "hold 1", ""]
        with open(scene, "w") as f:
            f.write("\n".join(lines))
        text, _ = bo.runScript(
            s, display, env, wrappers, ["-context", url], ["wait 40000", "quit"],
            os.path.join(s.state, "png"), "mdwrapped",
            {"ECCE_PANEL_MODE": "detail", "ECCE_OPEN_PANEL": "Geometry Trace",
             "ECCE_VIEWER_SCENE": scene,
             "ECCE_VIEWER_SCENE_OUT": os.path.join(s.state, "mdwrapped")})
        for line in re.findall(r"GTSTRESS: .*", text):
            say(line)
        out = [int(n) for n in re.findall(r"GTSTRESS: outsidecell=(-?\d+)", text)]
        check(len(out) == len(frames) + 2, "%d reports (want %d)" % (len(out), len(frames) + 2))
        if len(out) == len(frames) + 2:
            for f, n in zip(frames, out):
                check(n == 0, "frame %d: %d of 256 atoms outside the cell (want 0)" % (f, n))
            check(out[3] > 0, "unwrapped: the stored positions leave the cell (%d)" % out[3])
            check(out[4] == 0, "wrapped again: %d atoms outside" % out[4])
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()
        shutil.rmtree(work, ignore_errors=True)
    failures = bo.failures
    say("FAILED: " + "; ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
