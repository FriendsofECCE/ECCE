#!/usr/bin/env python3
"""Rigid Scan panel on a stored ECCE-QM Energy scan (#1592), headless.

    tests/apps/ecceqm_rigid_scan_panel_test.py [--build build-cmake] [--png DIR]

Opens the Builder (Viewer) on fixtures/calc-h2-rigidscan-ecceqm, a completed
ECCE-QM Energy run with a scanned H-H distance (13 points, 0.6-3.0 A) and the
Props SCANCOORD, SCANENERGY and SCANGEOM, then asks the Properties menu for
"Rigid Scan" as a user would.  Checked: the panel opens, "Relaxed Scan" is not
offered for an Energy run, and the panel exports the stored 13 points.  Exit
status 77 (skip) without Xvfb, import or the binaries.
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
FIXTURE = os.path.join(HERE, "fixtures", "calc-h2-rigidscan-ecceqm")


def numbers(path):
    """The numbers between the tags of a stored vector property."""
    text = open(path).read()
    body = text[text.index(">", text.index("<vector")) + 1:text.index("</vector>")]
    return [float(v) for v in body.split()]


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", default=os.path.join(REPO, "build-cmake"))
    ap.add_argument("--png")
    ap.add_argument("--keep", action="store_true")
    args = ap.parse_args()
    build = os.path.abspath(args.build)
    for tool in ("Xvfb", "import"):
        if not shutil.which(tool, path=os.environ.get("PATH", "") + os.pathsep + "/usr/sbin"):
            harness.skip("%s is not installed" % tool)
    harness.prerequisites(build, ())
    for exe in bo.GUI:
        if not os.access(os.path.join(build, exe), os.X_OK):
            harness.skip("%s is not built in %s" % (exe, build))
    import xdisplay

    coord = numbers(os.path.join(FIXTURE, "Props", "SCANCOORD"))
    energy = numbers(os.path.join(FIXTURE, "Props", "SCANENERGY"))
    check(len(coord) == len(energy) == 13, "the fixture holds 13 scan points")

    s = harness.Session(build, "rigidscan", {}, local=True, keep=args.keep)
    png = args.png or os.path.join(s.state, "png")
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
        calc = os.path.join(project, "calc-h2-rigidscan")
        shutil.rmtree(calc, ignore_errors=True)
        shutil.copytree(FIXTURE, calc)

        csv = os.path.join(s.state, "rigid-scan.csv")
        lines = ["background 1 1 1", "wait 6000", "panel Relaxed Scan",
                 "panel Rigid Scan", "wait 3000", "shot panel",
                 "scancsv %s hartree" % csv, "quit"]
        text, shots = bo.runScript(
            s, display, env, wrappers, ["-context", "file://" + calc + "/"],
            lines, png, "rigidscan", {"ECCE_PANEL_MODE": "detail",
                                      "ECCE_DEBUG_PANELS": "1"})
        say("screenshot: %s" % shots.get("panel"))
        for line in re.findall(r"^(?:ECCE_BUILDER_SCRIPT: (?:panel|scancsv).*|\[PANELS\].*Scan.*)$",
                               text, re.M):
            say(line)
        check(re.search(r"^ECCE_BUILDER_SCRIPT: panel Rigid Scan: ok$", text, re.M) is not None,
              "the Properties menu offers Rigid Scan for an Energy scan")
        check(re.search(r"^ECCE_BUILDER_SCRIPT: panel Relaxed Scan: ok$", text, re.M) is None,
              "Relaxed Scan is not offered for an Energy scan")
        check("scancsv points=13 ok" in text, "the panel exported 13 scan points")
        check("segmentation" not in text.lower(), "no crash in the Builder log")
        if os.path.exists(csv):
            rows = [l.split(",") for l in open(csv).read().splitlines()
                    if l and not l.startswith("#")][1:]
            rows.sort(key=lambda r: int(r[0]))
            check(len(rows) == 13, "one csv row per scan point")
            check(all(abs(float(r[1]) - c) < 1e-4 for r, c in zip(rows, coord)),
                  "the panel's distances are the stored ones")
            check(all(abs(float(r[2]) - e) < 1e-5 for r, e in zip(rows, energy)),
                  "the panel's energies are the stored ones")
        else:
            check(False, "the csv exists")
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()
    failures = bo.failures
    say("FAILED: " + "; ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
