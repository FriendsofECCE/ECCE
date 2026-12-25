#!/usr/bin/env python3
"""The Primitive Cell button of the Periodic Builder (#1523), headless.

    tests/apps/primitive_cell_test.py [--build DIR] [--keep]

Silicon from one atom and Fd-3m: 8 atoms become 2 in a cell of 3.84 A, a
second click changes nothing and says so, one Undo brings the cube and its
space group back, Redo the small cell.  A replicated cube gives the same cell.

Exit status 77 (skip) without Xvfb or the built Builder.
"""
import argparse
import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tests", "launch"))

import builder_edit_bugs_test as eb  # noqa: E402
import builder_overlay_test as bo  # noqa: E402
import harness  # noqa: E402
from harness import say  # noqa: E402

check = eb.check
CUBE = ["wait 3000", "add Si Lone 0 0 0", "wait 1000", "panel Periodic Builder", "wait 1500",
        "pbc create", "wait 1000", "pbc type Lattice", "pbc cell 5.43 5.43 5.43 90 90 90", "wait 500",
        "pbc spacegroup Fd-3m", "pbc generate", "wait 1500"]


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", default=os.path.join(REPO, "build-cmake"))
    ap.add_argument("--keep", action="store_true")
    args = ap.parse_args()
    build = os.path.abspath(args.build)
    if not shutil.which("Xvfb"):
        harness.skip("Xvfb is not installed")
    harness.prerequisites(build, ())
    if not os.access(os.path.join(build, "builder"), os.X_OK):
        harness.skip("builder is not built in %s" % build)
    import xdisplay
    s = harness.Session(build, "primitivecell", {}, local=True, keep=args.keep)
    #  Generate runs genmollat; without it the cube stays one atom.
    for exe in bo.GUI + ("genmollat", "genmollat_cpp"):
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
        xdisplay.SCREEN = "1366x768x24"
        display = xdisplay.Display().__enter__()
        env = s.env({"DISPLAY": display.name, "GTK_THEME": "Adwaita",
                     "PATH": wrappers + os.pathsep + s.env()["PATH"]})
        lines = CUBE + ["pbc info", "pbc primitive", "wait 1000", "pbc info", "info",
                        "pbc primitive", "wait 500", "pbc info",
                        "undo", "wait 1000", "pbc info", "redo", "wait 1000", "pbc info",
                        "undo", "wait 1000", "pbc info", "redo", "wait 1000", "pbc info",
                        "undo", "wait 1000", "pbc replicate 2 2 1", "wait 1000",
                        "pbc primitive", "wait 1000", "pbc info", "quit"]
        text = eb.runBuilder(s, env, wrappers, "silicon", lines, structure=None)
        seen = re.findall(r"PBC: lattice=1 atoms=(\d+) a=([\d.]+) spacegroup=(\S+)", text)
        seen = [(int(n), round(float(a), 2), group) for n, a, group in seen]
        notes = re.findall(r"PBC: text=(.*)", text)
        cube, small = (8, 5.43, "Fd-3m"), (2, 3.84, "P1")
        if not check(seen == [cube, small, small, cube, small, cube, small, small],
                     "cube, small, small, undone, redone, both again, from a replicated cube (%s)" % seen):
            say("\n".join("      | " + l for l in text.splitlines()[-30:]))
            return 1
        check("8 -> 2 atoms" in notes[1], "the panel says what was done (%s)" % notes[1])
        check("already the smallest" in notes[2], "and that there is nothing to do (%s)" % notes[2])
        check("nubs=0" in text, "no open bonds are left")
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()
    say("FAILED: " + "; ".join(eb.failures) if eb.failures else "PASSED")
    return 1 if eb.failures else 0


if __name__ == "__main__":
    sys.exit(main())
