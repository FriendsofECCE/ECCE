#!/usr/bin/env python3
"""One energy unit for every open panel (#520), headless, tree's own binaries.

    tests/apps/energy_unit_follow_test.py [--build build-cmake] [--png DIR]

A calculation with scan, IRC and geometry-step energies is opened with the
Relaxed Scan, IRC Path and Geometry Trace panels beside each other (then
without the trace, which gives Geometry Step Plots).  A new user sees kJ/mol in all of them; a unit picked in one
panel is drawn by the others at once; the next start keeps it; a CSV that a
script asks for without naming a unit stays in kJ/mol.  The heights of the
curves are compared with factors made here from the SI constants.
Exit status 77 (skip) without Xvfb or binaries.
"""

import argparse
import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import scan_panel_test as sp  # noqa: E402
from scan_panel_test import REPO, bo, check, harness, say  # noqa: E402

KJ = 4.3597447222071e-18 * 6.02214076e23 / 1000.0
FACTOR = {"kJ/mol": KJ, "kcal/mol": KJ / 4.184, "Hartree": 1.0}
PANELS = ("Relaxed Scan", "IRC Path", "Geometry Trace")
STEPS = ("Relaxed Scan", "IRC Path", "Geometry Step Plots")


def states(text):
    """The report blocks of the energyunit command, one dict per call."""
    found = []
    last = None
    for line in text.splitlines():
        m = re.search(r"BUILDER: energyunit (.+?) \| (.+?) \| (.*?) \| (-?[\d.]+)", line)
        if not m:
            last = None
            continue
        if last is None:
            last = {}
            found.append(last)
        last[m.group(1)] = (m.group(2), m.group(3), float(m.group(4)))
    return found


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", default=os.path.join(REPO, "build-cmake"))
    ap.add_argument("--png")
    ap.add_argument("--keep", action="store_true")
    args = ap.parse_args()
    build = os.path.abspath(args.build)
    if not shutil.which("Xvfb", path=os.environ.get("PATH", "") + os.pathsep + "/usr/sbin"):
        harness.skip("Xvfb is not installed")
    harness.prerequisites(build, ())
    for exe in bo.GUI:
        if not os.access(os.path.join(build, exe), os.X_OK):
            harness.skip("%s is not built in %s" % (exe, build))
    import xdisplay

    s = harness.Session(build, "energyunit", {}, local=True, keep=args.keep)
    png = args.png or os.path.join(s.state, "png")
    os.makedirs(png, exist_ok=True)
    for exe in bo.GUI:
        harness.link(os.path.join(build, exe), os.path.join(s.home, "bin", exe))
    wrappers = os.path.join(s.state, "wrappers")
    shutil.rmtree(wrappers, ignore_errors=True)
    shutil.copytree(os.path.join(build, "wrappers"), wrappers)
    for entry in os.listdir(wrappers):
        os.chmod(os.path.join(wrappers, entry), 0o755)

    coord, energy = sp.golden("SCANCOORD"), sp.golden("SCANENERGY")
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
        calc = os.path.join(project, "calc-h2o2-scan")
        shutil.rmtree(calc, ignore_errors=True)
        shutil.copytree(sp.BASE, calc, symlinks=True)
        props = os.path.join(calc, "Props")
        for name in os.listdir(props):
            if name != "ESCF":
                os.unlink(os.path.join(props, name))
        with open(os.path.join(calc, "Parameters", "chemsys.mvm"), "w") as f:
            f.write(sp.H2O2)
        frames = sp.allxyzFrames()
        for name, body in (
                ("SCANCOORD", sp.vector("SCANCOORD", coord, "Degree")),
                ("SCANENERGY", sp.vector("SCANENERGY", energy, "Hartree")),
                ("SCANGEOM", sp.tsvector(frames)),
                ("IRCCOORD", sp.vector("IRCCOORD", coord, "amu^1/2 bohr")),
                ("IRCENERGY", sp.vector("IRCENERGY", energy, "Hartree")),
                ("IRCGEOM", sp.tsvector(frames).replace("SCANGEOM", "IRCGEOM")),
                ("GEOMTRACE", sp.tsvector(frames).replace("SCANGEOM", "GEOMTRACE")),
                ("TEVEC", '<?xml version="1.0" encoding="UTF-8" standalone="yes" ?>\n'
                 '<tsvector name="TEVEC" rowLabel="Geometry Step" units="Hartree">\n'
                 + "".join('  <step number="%d">%.8f</step>\n' % (i + 1, e)
                           for i, e in enumerate(energy)) + "</tsvector>\n")):
            with open(os.path.join(props, name), "w") as f:
                f.write(body)

        def heights(unit):
            """The largest value of each curve in that unit."""
            step = max(energy) if unit == "Hartree" else \
                (max(energy) - energy[0]) * FACTOR[unit]
            return {"Relaxed Scan": (max(energy) - min(energy)) * FACTOR[unit],
                    "IRC Path": (max(energy) - energy[0]) * FACTOR[unit],
                    "Geometry Trace": step, "Geometry Step Plots": step}

        def compare(state, unit, what, panels=PANELS):
            for name in panels:
                if name not in state:
                    check(False, "%s: %s is open" % (what, name))
                    continue
                shown, axis, top = state[name]
                want = heights(unit)[name]
                check(shown == unit and unit in axis
                      and abs(top - want) < 2e-5 * max(1, abs(want)),
                      "%s: %s in %s, highest %.6f" % (what, name, axis, top))

        def run(tag, lines, panels=PANELS):
            text, _shots = bo.runScript(
                s, display, env, wrappers, ["-context", "file://" + calc + "/"],
                ["wait 5000", "background 1 1 1"] +
                ["panel " + p for p in panels[1:]] + ["wait 1500"] + lines + ["quit"],
                png, tag, {"ECCE_PANEL_MODE": "detail", "ECCE_OPEN_PANEL": PANELS[0]})
            check("segmentation" not in text.lower(), "%s: no crash" % tag)
            return text

        csv = os.path.join(s.state, "plain.csv")
        csvEh = os.path.join(s.state, "eh.csv")
        text = run("energyunit", [
            "energyunit", "shot kj", "energyunit kcal/mol", "wait 500", "shot kcal",
            "panel Relaxed Scan", "wait 500", "shot scan",
            "energyunit Hartree", "scancsv " + csv, "scancsv %s hartree" % csvEh,
            "energyunit kcal/mol"])
        got = states(text)
        if len(got) != 4:
            say("\n".join(l for l in text.splitlines() if "rror" in l)[:800])
            say(text[-3000:])
            check(False, "four reports, got %d" % len(got))
            return 1
        for state, unit, what in zip(got, ("kJ/mol", "kcal/mol", "Hartree", "kcal/mol"),
                                     ("new user", "kcal/mol picked", "Hartree picked", "back")):
            compare(state, unit, what)
        for path, unit in ((csv, "kJ/mol"), (csvEh, "Hartree")):
            rows = [l.split(",") for l in open(path) if l.strip() and l[0] != "#"]
            check(rows[0][3].strip() == "relative_energy_" + unit,
                  "the CSV header names %s" % rows[0][3].strip())
            top = max(float(r[3]) for r in rows[1:])
            check(abs(top - heights(unit)["Relaxed Scan"]) < 2e-5,
                  "the CSV is in %s: %.6f" % (unit, top))

        os.unlink(os.path.join(props, "GEOMTRACE"))
        again = states(run("energyunit2", ["energyunit", "energyunit kJ/mol"], STEPS))
        check(len(again) == 2, "two reports after the second start")
        for state, unit, what in zip(again, ("kcal/mol", "kJ/mol"), ("next start", "kJ/mol picked")):
            compare(state, unit, what, STEPS)
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()
    failures = bo.failures
    say("FAILED: " + "; ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
