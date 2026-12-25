#!/usr/bin/env python3
"""Builder: a click on a measure's number opens its edit prompt (#716), and
does nothing else (#1500); two numbers on one bond don't overlap (#1499).

    tests/apps/builder_measure_label_test.py [--build DIR] [--keep]
Headless on benzene.car through ECCE_BUILDER_SCRIPT.  Measure distance,
angle and torsion are made as the Measure toolbar makes them; "labelclick"
sends a wx left click on the middle of the drawn number, and the script
hook logs the edit prompt instead of opening it.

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

# Two waters, atom 2 the hydrogen of the bond O1-H2...O4 (1.95 A, 175 degrees).
DIMER = (("O", 0.000, 0.000, 0.0), ("H", 0.965, 0.000, 0.0),
         ("H", -0.248, 0.932, 0.0), ("O", 2.908, 0.170, 0.0),
         ("H", 3.230, -0.300, 0.770), ("H", 3.230, -0.300, -0.770))


def dimerCar(path):
    with open(path, "w") as f:
        f.write("!BIOSYM archive 3\nPBC=OFF\ndimer\n!DATE Mon Oct 05 "
                "12:00:00 2026\n")
        for n, (sym, x, y, z) in enumerate(DIMER, 1):
            f.write("%-6s %14.9f %14.9f %14.9f XXXX 1      %-2s      %-2s"
                    "  0.000\n" % ("%s%d" % (sym, n), x, y, z, sym.lower(), sym))
        f.write("end\nend\n")


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", default=os.path.join(REPO, "build-cmake"))
    ap.add_argument("--keep", action="store_true")
    ap.add_argument("--shots", help="folder for pictures of the hydrogen bond")
    args = ap.parse_args()
    build = os.path.abspath(args.build)
    if not shutil.which("Xvfb"):
        harness.skip("Xvfb is not installed")
    harness.prerequisites(build, ())
    if not os.access(os.path.join(build, "builder"), os.X_OK):
        harness.skip("builder is not built in %s" % build)
    import xdisplay

    s = harness.Session(build, "measurelabel", {}, local=True, keep=args.keep)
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
        xdisplay.SCREEN = "1366x768x24"
        display = xdisplay.Display().__enter__()
        env = s.env({"DISPLAY": display.name, "GTK_THEME": "Adwaita",
                     "PATH": wrappers + os.pathsep + s.env()["PATH"]})
        lines = ["wait 3000",
                 "measure dist 1 2", "wait 1500", "labelclick dist",
                 "measure angle 1 2 3", "wait 1500", "labelclick angle",
                 "measure torsion 1 2 3 4", "wait 1500", "labelclick torsion",
                 "quit"]
        text = eb.runBuilder(s, env, wrappers, "labels", lines)
        got = re.findall(r"BUILDER: measure popup (\w+) (\S+)", text)
        say("popups: %s" % (got,))
        if len(got) != 3:
            say("\n".join("      | " + l for l in text.splitlines()[-30:]))
        kinds = [k for k, _ in got]
        check(kinds == ["distance", "angle", "torsion"],
              "a click on the number opens the distance, angle and torsion "
              "prompts (%s)" % kinds)
        check("FAIL" not in text, "no script command failed")

        #  In Atom mode a click on an atom adds one to it; the number of a
        #  distance as short as this is drawn over its atoms.
        lines = ["wait 3000", "zoom 0.15", "wait 500", "mode atom",
                 "measure dist 1 2", "wait 1500", "measurelabels",
                 "labelclick dist", "wait 500", "measurelabels", "quit"]
        text = eb.runBuilder(s, env, wrappers, "atommode", lines)
        atoms = re.findall(r"BUILDER: (\d+) atoms", text)
        got = re.findall(r"BUILDER: measure popup (\w+)", text)
        check(got == ["distance"] and len(atoms) == 2 and atoms[0] == atoms[1],
              "in Atom mode the click opens the value and adds no atom "
              "(%s, atoms %s)" % (got, atoms))

        #  An angle whose legs are short on the screen, with a distance along
        #  one of them and one across.
        lines = ["wait 3000", "zoom 3", "wait 500",
                 "measure dist 1 2", "measure angle 1 2 3", "measure dist 2 3",
                 "wait 1500", "measurelabels", "quit"]
        text = eb.runBuilder(s, env, wrappers, "overlap", lines)
        box = [tuple(map(int, m)) for m in re.findall(
            r"measure label at (-?\d+) (-?\d+) width (\d+)", text)]
        clash = [(a, b) for i, a in enumerate(box) for b in box[i + 1:]
                 if a[0] < b[0] + b[2] and b[0] < a[0] + a[2]
                 and abs(a[1] - b[1]) < 15]
        check(len(box) == 3 and not clash,
              "three numbers close together can all be read (%s, overlapping %s)"
              % (box, clash))

        #  Zoomed in until a bond's middle is outside the view.
        lines[1] = "zoom 0.15"
        text = eb.runBuilder(s, env, wrappers, "edge", lines)
        view = re.search(r"BUILDER: view (\d+) (\d+)", text)
        box = [tuple(map(int, m)) for m in re.findall(
            r"measure label at (-?\d+) (-?\d+) width (\d+)", text)]
        #  A number more than four lines (56 pixels) outside is not drawn.
        wide, high = map(int, view.groups()) if view else (0, 0)
        out = [max(-x, x + w - wide, -y, y - (high - 14)) for x, y, w in box]
        check(any(o <= 1 for o in out) and
              all(o <= 1 or o > 54 for o in out),
              "numbers near the edge stay inside the view (%s in %s)"
              % (box, view and view.groups()))

        #  Distance and angle of one hydrogen bond: both numbers sit at the
        #  hydrogen.  At three sizes of the view.
        dimer = os.path.join(s.state, "dimer.car")
        dimerCar(dimer)
        for zoom in ("1", "1.5", "3"):
            lines = ["wait 3000", "zoom " + zoom, "wait 500",
                     "measure dist 2 4", "measure angle 1 2 4", "wait 1500",
                     "measurelabels"]
            if args.shots:
                lines += ["background 1 1 1", "wait 1000", "shot hbond-" + zoom]
            text = eb.runBuilder(s, env, wrappers, "hbond", lines + ["quit"],
                                 args.shots, structure=dimer)
            box = [tuple(map(int, m)) for m in re.findall(
                r"measure label at (-?\d+) (-?\d+) width (\d+)", text)]
            clash = len(box) == 2 and (
                box[0][0] < box[1][0] + box[1][2] and
                box[1][0] < box[0][0] + box[0][2] and
                abs(box[0][1] - box[1][1]) < 15)
            check(len(box) == 2 and not clash,
                  "hydrogen bond at %s: distance and angle can be read (%s)"
                  % (zoom, box))
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()
    say("FAILED: " + "; ".join(eb.failures) if eb.failures else "PASSED")
    return 1 if eb.failures else 0


if __name__ == "__main__":
    sys.exit(main())
