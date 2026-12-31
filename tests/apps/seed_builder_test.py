#!/usr/bin/env python3
"""Seeds in the Builder (#953), real Builder, headless.

    tests/apps/seed_builder_test.py [--build build-cmake] [--keep]

The water frequency calculation is opened twice, without a seed and with
the Lab 1 seed (ECCE_SEED=0001-2).  With it, the Properties menu still
offers MOs, the MO Diagram, Vibrational Frequencies and any charges panel
offered without a seed, but no Isotope Pattern and no Dipole Moment; the
Periodic Builder item of the Tools menu is hidden.
Exit status 77 (skip) without Xvfb or binaries.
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

import builder_overlay_test as bo  # noqa: E402
import harness  # noqa: E402
from harness import say  # noqa: E402



def check(ok, what):
    bo.check(bool(ok), what)
    return bool(ok)

FIXTURE = os.path.join(HERE, "fixtures", "calc-water-vib")
SHOWN = ["MOs", "MO Diagram", "Vibrational Frequencies", "Mulliken Charges",
         "Partial Charges", "Bond Orders"]
HIDDEN = ["Isotope Pattern", "Dipole Moment"]


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", default=os.path.join(REPO, "build-cmake"))
    ap.add_argument("--keep", action="store_true")
    args = ap.parse_args()
    build = os.path.abspath(args.build)
    for tool in ("Xvfb",):
        if not shutil.which(tool, path=os.environ.get("PATH", "") + os.pathsep + "/usr/sbin"):
            harness.skip("%s is not installed" % tool)
    harness.prerequisites(build, ())
    for exe in bo.GUI:
        if not os.access(os.path.join(build, exe), os.X_OK):
            harness.skip("%s is not built in %s" % (exe, build))
    import xdisplay

    s = harness.Session(build, "seed", {}, local=True, keep=args.keep)
    png = os.path.join(s.state, "png")
    os.makedirs(png, exist_ok=True)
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
        project = os.path.join(s.localData(), "users", "local", "qm")
        os.makedirs(project, exist_ok=True)
        shutil.copy(bo.PROJECT_META, os.path.join(project, ".ecce-meta"))
        calc = os.path.join(project, "calc-water-vib")
        shutil.rmtree(calc, ignore_errors=True)
        shutil.copytree(FIXTURE, calc, symlinks=True)
        shutil.copy(os.path.join(HERE, "fixtures", "calc-water-freq-g16",
                                 ".ecce-meta"), calc)
        lines = ["wait 5000"] + ["propertyitem " + n for n in SHOWN + HIDDEN] + \
                ["menustate Periodic Builder", "quit"]
        seen = {}
        for name, extra in (("plain", {}), ("lab1", {"ECCE_SEED": "0001-2"})):
            extra["ECCE_PANEL_MODE"] = "detail"
            text, _ = bo.runScript(s, display, env, wrappers,
                                   ["-context", "file://" + calc + "/"], lines, png,
                                   "seed-" + name, extra)
            items = dict(re.findall(r"BUILDER: propertyitem (.+?) present=(\d)", text))
            menu = re.findall(r"BUILDER: menu Periodic Builder enabled=(-?\d)(?: hidden=(\d))?",
                              text)
            seen[name] = (items, menu)
            say("%s: %s %s" % (name, items, menu))
        plain, lab1 = seen["plain"][0], seen["lab1"][0]
        check(plain.get("Isotope Pattern") == "1" and plain.get("MO Diagram") == "1",
              "no seed: Isotope Pattern and MO Diagram offered: %s" % plain)
        check(seen["plain"][1][:1] and seen["plain"][1][0][1] == "0",
              "no seed: Periodic Builder shown: %s" % seen["plain"][1])
        for n in SHOWN:
            check(lab1.get(n) == plain.get(n),
                  "Lab 1: %s as without a seed (%s)" % (n, plain.get(n)))
        check(lab1.get("MO Diagram") == "1", "Lab 1: the MO Diagram is offered")
        for n in HIDDEN:
            check(lab1.get(n) == "0", "Lab 1: no %s: %s" % (n, lab1.get(n)))
        check(seen["lab1"][1][:1] and seen["lab1"][1][0][1] == "1",
              "Lab 1: the Periodic Builder item is hidden: %s" % seen["lab1"][1])
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()
    failures = bo.failures
    say("FAILED: " + "; ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
