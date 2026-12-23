#!/usr/bin/env python3
"""Tools > Polymer Crystal in a real Builder, headless (#694).

    tests/apps/polymer_panel_test.py [--build DIR] [--keep] [--shots DIR]

Polyethylene is built as a 2 x 2 x 3 crystal, undone, cut to an oligomer;
the panel is opened at 1366 x 768 for the picture.  The geometry itself is
checked in tests/polymer.  Exit status 77 (skip) without Xvfb or the Builder.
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


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", default=os.path.join(REPO, "build-cmake"))
    ap.add_argument("--keep", action="store_true")
    ap.add_argument("--shots")
    args = ap.parse_args()
    build = os.path.abspath(args.build)
    if not shutil.which("Xvfb"):
        harness.skip("Xvfb is not installed")
    harness.prerequisites(build, ())
    if not os.access(os.path.join(build, "builder"), os.X_OK):
        harness.skip("builder is not built in %s" % build)
    import xdisplay

    s = harness.Session(build, "polymerpanel", {}, local=True, keep=args.keep)
    for exe in bo.GUI + ("autosym", "cleansym", "cleansym_cpp"):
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
        shots = os.path.abspath(args.shots) if args.shots else None
        if shots:
            os.makedirs(shots, exist_ok=True)
        lines = ["wait 3000", "panel Polymer Crystal", "wait 1000",
                 "polymer choose polyethylene", "polymer crystal 2 2 3",
                 "polymer info", "wait 1500", "info", "shot polymer-crystal",
                 "undo", "wait 1000", "info",
                 "polymer oligomer 5", "polymer info", "wait 1000", "info",
                 "shot polymer-oligomer",
                 "polymer text cell 1 2; C 0 0 0", "polymer crystal 1 1 1",
                 "polymer info", "info",
                 # Ethane, its end H atoms the last two, as a repeat unit.
                 "polymer choose polyethylene", "polymer oligomer 1", "info",
                 "select 7 8", "polymer torsions 180 density=1.0 chains=2",
                 "polymer info", "wait 1500", "info", "shot polymer-torsions",
                 "polymer torsions density=0.9", "polymer info", "info",
                 "polymer torsions 180 60 60", "polymer info", "info", "quit"]
        text = eb.runBuilder(s, env, wrappers, "polymer", lines, shots)
        states = re.findall(r"BUILDER: atoms=(\d+) lattice=(\w+)", text)
        want = [("144", "yes"), ("12", "no"), ("32", "no"), ("32", "no"),
                ("8", "no"), ("12", "yes"), ("12", "yes"), ("12", "yes")]
        ok = check(states == want, "crystal, undo, decane, refused text, "
                   "ethane, crystals from torsions, refused torsions "
                   "leave %s (%s)" % (want, states))
        ok = check("8 endless chains along [0 0 1]" in text and
                   "Density 1.008" in text, "the panel reports the crystal") and ok
        ok = check("POLYMER: Line 1: cell needs" in text,
                   "a wrong cell line is explained in the panel") and ok
        ok = check(len(re.findall(r"c = 2\.5[34]\d \u00c5", text)) >= 2 and
                   "Density 1.000" in text and "Density 0.900" in text and
                   "drew before is used again" in text,
                   "ethane becomes polyethylene, then with another density") and ok
        ok = check("but 3 torsions were given" in text,
                   "a wrong number of torsions is explained") and ok
        if not ok:
            say("\n".join("      | " + l for l in text.splitlines()[-40:]))
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()
    say("FAILED: " + "; ".join(eb.failures) if eb.failures else "PASSED")
    return 1 if eb.failures else 0


if __name__ == "__main__":
    sys.exit(main())
