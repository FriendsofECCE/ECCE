#!/usr/bin/env python3
"""Isotope Pattern panel (#1225), real Builder, headless.

    tests/apps/isotope_panel_test.py [--build build-cmake] [--keep]

Water is opened. A charge set by hand is gone after From structure, also when
the formula did not change, and a formula typed without Enter is the one that
is exported. A formula that cannot be read gives no file and says why.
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

check = bo.check
FIXTURE = os.path.join(HERE, "fixtures", "calc-water-vib")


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

    s = harness.Session(build, "isotope", {}, local=True, keep=args.keep)
    png = os.path.join(s.state, "png")
    os.makedirs(png, exist_ok=True)
    for exe in bo.GUI:
        harness.link(os.path.join(build, exe), os.path.join(s.home, "bin", exe))
    harness.link(os.path.join(REPO, "scripts", "ecce_isotopes.py"),
                 os.path.join(s.home, "bin", "ecce-isotopes"))
    wrappers = os.path.join(s.state, "wrappers")
    shutil.rmtree(wrappers, ignore_errors=True)
    shutil.copytree(os.path.join(build, "wrappers"), wrappers)
    for entry in os.listdir(wrappers):
        os.chmod(os.path.join(wrappers, entry), 0o755)
    say("binaries: %s" % os.path.realpath(os.path.join(s.home, "bin", "builder")))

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
        #  calc-water-vib has no .ecce-meta of its own; this one is a
        #  Gaussian-16 water calculation like it.
        shutil.copy(os.path.join(HERE, "fixtures", "calc-water-freq-g16",
                                 ".ecce-meta"), calc)

        water, typed, none = (os.path.join(s.state, n + ".csv")
                              for n in ("water", "typed", "none"))
        lines = ["wait 5000", "propertyitem Isotope Pattern",
                 "property Isotope Pattern", "wait 1000",
                 "propertyitem Isotope Pattern", "isotope state",
                 "isotope charge 2", "isotope from", "isotope csv " + water,
                 "isotope type CO2", "isotope csv " + typed,
                 "isotope type Zz9", "isotope csv " + none,
                 "isotope from", "quit"]
        text, _ = bo.runScript(s, display, env, wrappers,
                               ["-context", "file://" + calc + "/"], lines, png,
                               "isotope", {"ECCE_PANEL_MODE": "detail"})
        items = re.findall(r"BUILDER: propertyitem Isotope Pattern present=(\d) "
                           r"checked=(\d) pane=(\d)", text)
        check(items[:1] == [("1", "0", "0")],
              "Isotope Pattern is offered unchecked, no panel yet (#1552): %s" % items[:1])
        check(items[1:2] == [("1", "1", "1")],
              "choosing it makes and opens the panel: %s" % items[1:2])
        rows = re.findall(r"BUILDER: isotope formula=(\S*) charge=(\S+) drawn=(\S+) "
                          r"drawncharge=(\S+)", text)
        check(len(rows) == 9 and rows[0] == ("H2O", "0", "H2O", "0"),
              "the panel starts with neutral water: %s" % rows[:1])
        if len(rows) != 9:
            say(text[-2000:])
            return 1
        check(rows[1][3] == "2", "the charge is set by hand")
        check(rows[2] == rows[0], "From structure brings the charge back: %s" % (rows[2],))
        check(open(water).readline().startswith("# H2O, charge 0"), "water is exported")
        check(os.path.exists(typed) and
              open(typed).readline().startswith("# CO2, charge 0"),
              "a formula typed without Enter is the one exported")
        check("isotope csv %s: FAIL: No pattern" % none in text and
              not os.path.exists(none), "no file from a formula that cannot be read")
        check(rows[8] == rows[0], "From structure brings the formula back")
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()
    failures = bo.failures
    say("FAILED: " + "; ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
