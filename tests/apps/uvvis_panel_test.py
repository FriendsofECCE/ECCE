#!/usr/bin/env python3
"""UV/Vis Spectrum panel (#383), real Builder, headless: the form of the
rotatory strengths and the calculation to compare with.

    tests/apps/uvvis_panel_test.py [--build build-cmake] [--keep]

A calculation with only length strengths names that form in its disabled
choice. Beside a calculation with both forms it is drawn in the length form,
and in the velocity form it is left out of the ECD spectrum and the panel
says so. Exit status 77 (skip) without Xvfb or binaries.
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


def makeCalc(project, name, forms):
    calc = os.path.join(project, name)
    shutil.rmtree(calc, ignore_errors=True)
    shutil.copytree(FIXTURE, calc, symlinks=True)
    shutil.copy(os.path.join(HERE, "fixtures", "calc-water-freq-g16", ".ecce-meta"), calc)
    values = {"EXCIENERGY": "7.1 8.2 9.3", "EXCIOSC": "0.1 0.2 0.05"}
    for form in forms:
        values["EXCIROT" + form] = "12.5 -30.0 4.0"
    for prop, numbers in values.items():
        with open(os.path.join(calc, "Props", prop), "w") as f:
            f.write('<?xml version="1.0" encoding="utf-8" ?>\n<vector name="%s" rows="3" '
                    'units="%s" rowLabel="State">%s</vector>\n'
                    % (prop, "eV" if prop == "EXCIENERGY" else "", numbers))
    return calc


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

    s = harness.Session(build, "uvvis", {}, local=True, keep=args.keep)
    png = os.path.join(s.state, "png")
    os.makedirs(png, exist_ok=True)
    for exe in bo.GUI:
        harness.link(os.path.join(build, exe), os.path.join(s.home, "bin", exe))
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
        both = makeCalc(project, "calc-both", ("LEN", "VEL"))
        length = makeCalc(project, "calc-length", ("LEN",))

        def run(calc, name, commands):
            text, _ = bo.runScript(
                s, display, env, wrappers, ["-context", "file://" + calc + "/"],
                ["wait 6000"] + ["uvvis " + c for c in commands] + ["quit"], png, name,
                {"ECCE_PANEL_MODE": "detail", "ECCE_OPEN_PANEL": "UV/Vis Spectrum"})
            rows = re.findall(r"BUILDER: uvvis form=(\S+) choice=(\d) ecd=(\d+) "
                              r"compare=(\S+) compareecd=(\d+) listed=(\d+) note=(.*)", text)
            if not check(len(rows) == len(commands), "%s: every command answered" % name):
                say(text[-1500:])
                sys.exit(1)
            return rows

        r = run(length, "one", ["state"])
        check(r[0][:3] == ("length", "0", "3"),
              "a calculation with length strengths only says so: %s" % (r[0],))
        r = run(both, "two", ["state", "compare calc-length", "form length",
                              "form velocity", "compare none", "open"])
        check(r[0][:5] == ("velocity", "1", "3", "None", "0"), "velocity first: %s" % (r[0],))
        check(r[1][3:5] == ("calc-length", "0") and "length form only" in r[1][6],
              "length strengths are not drawn as velocity ones: %s" % (r[1],))
        check(r[2][:1] + r[2][3:5] == ("length", "calc-length", "3") and not r[2][6],
              "in the length form both are drawn: %s" % (r[2],))
        check(r[3][4] == "0" and "length form only" in r[3][6], "and back: %s" % (r[3],))
        check(r[4][3] == "None" and not r[4][6], "None takes the note away")
        check(r[0][5] == "0", "the folder is not read before the list is opened: %s" % (r[0],))
        check(r[5][3] == "None" and r[5][5] == "1", "opening the list fills it: %s" % (r[5],))
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()
    failures = bo.failures
    say("FAILED: " + "; ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
