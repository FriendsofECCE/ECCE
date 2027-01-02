#!/usr/bin/env python3
"""The powder reflection table of a large cell is not built row by row.

    tests/apps/diffraction_large_table_test.py [--build build-cmake]

A solvated MD box has a large cell and so tens of thousands of powder lines;
filling the table one row at a time, each measuring its text, held the GUI
thread for 10-15 s after the pattern came back, whatever the user was doing.
The table must be a virtual list that asks for the rows it draws.

The fixture is synthetic: a jittered water box of 3000 atoms in a
3.1 x 3.2 x 3.3 nm cell, written as a .gro, imported into a Builder with no
calculation and given to Tools > Diffraction ("diffraction" script command).
Checked: every line of the pattern is in the table, and the table is virtual.
Exit status 77 (skip) without Xvfb or the built binaries.
"""
import argparse
import os
import random
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(ROOT, "tests", "launch"))
import builder_overlay_test as bo
import harness
import packing_cells_test as pc

BOX = (3.1, 3.2, 3.3)   # nm
GRID = 10               # waters along each edge
MIN_LINES = 1000


def writeBox(path):
    rnd = random.Random(1562)
    lines = []
    n = 0
    for i in range(GRID):
        for j in range(GRID):
            for k in range(GRID):
                o = [(c + 0.5) * e / GRID + rnd.uniform(-0.03, 0.03)
                     for c, e in zip((i, j, k), BOX)]
                res = len(lines) // 3 + 1
                for name, d in (("OW", (0, 0, 0)), ("HW1", (0.0957, 0, 0)),
                                ("HW2", (-0.024, 0.0927, 0))):
                    n += 1
                    lines.append("%5d%-5s%5s%5d%8.3f%8.3f%8.3f" % (
                        res % 100000, "SOL", name, n % 100000,
                        o[0] + d[0], o[1] + d[1], o[2] + d[2]))
    with open(path, "w") as h:
        h.write("synthetic water box\n%5d\n" % len(lines))
        h.write("\n".join(lines) + "\n")
        h.write("%10.5f%10.5f%10.5f\n" % BOX)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--build", default=os.path.join(ROOT, "build-cmake"))
    args = ap.parse_args()
    build = os.path.abspath(args.build)
    harness.prerequisites(build, ())
    import xdisplay
    s = harness.Session(build, "diffraction-large-table", {}, local=True)
    work = os.path.join(s.state, "large")
    os.makedirs(work, exist_ok=True)
    for exe in pc.GUI:
        harness.link(os.path.join(build, exe), os.path.join(s.home, "bin", exe))
    shutil.copy(os.path.join(ROOT, "scripts", "ecce_xrd.py"), os.path.join(s.home, "bin", "ecce-xrd"))
    os.chmod(os.path.join(s.home, "bin", "ecce-xrd"), 0o755)
    wrappers = os.path.join(s.state, "wrappers")
    shutil.copytree(os.path.join(build, "wrappers"), wrappers)
    for entry in os.listdir(wrappers):
        os.chmod(os.path.join(wrappers, entry), 0o755)
    display = None
    try:
        if not s.services(True):
            bo.check(False, "isolated services start")
            return 1
        display = xdisplay.Display().__enter__()
        env = s.env({"DISPLAY": display.name, "GTK_THEME": "Adwaita",
                     "PATH": wrappers + os.pathsep + s.env()["PATH"]})
        gro = os.path.join(work, "box.gro")
        writeBox(gro)
        png, csv = os.path.join(work, "xrd.png"), os.path.join(work, "xrd.csv")
        lines = ["wait 1000", "import " + gro, "wait 1000",
                 "diffraction %s %s %s" % (png, csv, os.path.join(work, "given.xyz")),
                 "quit"]
        # runScript empties state/<prefix>, so it must not be the fixture's folder.
        text, _ = bo.runScript(s, display, env, wrappers, [], lines, work, "builder")
        bo.check("BUILDER: diffraction: done" in text, "the powder pattern of the box is calculated")
        m = re.search(r"BUILDER: diffraction table: rows=(\d+) listed=(\d+) virtual=(\d)", text)
        if not bo.check(bool(m), "the Diffraction view reports its reflection table"):
            print("  builder log tail:\n    " + "\n    ".join(l[:170] for l in text.splitlines()[-12:]))
        else:
            rows, listed, virtual = int(m.group(1)), int(m.group(2)), int(m.group(3))
            bo.check(rows >= MIN_LINES, "the large cell gives many lines (%d, at least %d)" % (rows, MIN_LINES))
            bo.check(listed == rows, "every line is in the table (%d of %d)" % (listed, rows))
            bo.check(virtual == 1, "the table is a virtual list, not filled row by row on the GUI thread")
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()
    harness.say("FAILED: " + "; ".join(bo.failures) if bo.failures else "PASSED")
    return 1 if bo.failures else 0


if __name__ == "__main__":
    sys.exit(main())
