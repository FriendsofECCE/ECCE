#!/usr/bin/env python3
"""NWChem MD Plots panel, headless, with the tree's own binaries (#869).

    tests/apps/nwchem_md_plots_test.py [--build build-cmake] [--png DIR]

A calculation gets a real .prp file and two made .pmf files among its
outputs; the script command "mdfiles" sets every control and exports.
Exit status 77 (skip) without Xvfb, import or binaries.
"""

import argparse
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tests", "launch"))

import builder_overlay_test as bo  # noqa: E402
import harness  # noqa: E402
import irc_panel_test as irc  # noqa: E402
from harness import say  # noqa: E402

check = bo.check
FIXTURES = os.path.join(REPO, "tests", "parsers", "fixtures", "nwchem")


def vector(name, values, units):
    return ('<?xml version="1.0" encoding="UTF-8" standalone="yes" ?>\n'
            '<vector name="%s" rowLabel="Geometry Step" rowLabels="%s" rows="%d" '
            'units="%s">%s</vector>\n'
            % (name, " ".join("%d-A" % (i + 1) for i in range(len(values))),
               len(values), units, "   ".join("%.6f" % v for v in values)))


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

    s = harness.Session(build, "nwchemmd", {}, local=True, keep=args.keep)
    png = args.png or os.path.join(s.state, "png")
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
        calc = os.path.join(project, "calc-nwchemmd")
        shutil.rmtree(calc, ignore_errors=True)
        shutil.copytree(irc.BASE, calc, symlinks=True)
        props = os.path.join(calc, "Props")
        for name in os.listdir(props):
            if name != "ESCF":
                os.unlink(os.path.join(props, name))
        with open(os.path.join(calc, "Parameters", "chemsys.mvm"), "w") as f:
            f.write(irc.HCN)
        with open(os.path.join(props, "TEMDVEC"), "w") as f:
            f.write(vector("TEMDVEC", [1.0, 2.0], "kJoule/Mole"))
        outputs = os.path.join(calc, "Outputs")
        os.makedirs(outputs, exist_ok=True)
        for name in ("md_dynamics.prp", "md_pmf-001.pmf", "md_pmf-002.pmf"):
            shutil.copy(os.path.join(FIXTURES, name), outputs)
        csv = os.path.join(s.state, "md.csv")
        picture = os.path.join(png, "frames.png")
        text, shots = bo.runScript(
            s, display, env, wrappers, ["-context", "file://" + calc + "/"],
            ["wait 6000", "mdfiles state", "shot panel",
             "mdfiles y Pressure;Temperature", "mdfiles csv %s" % csv,
             "mdfiles logy on", "mdfiles plot energy", "mdfiles directive 2",
             "mdfiles plot coordinates", "mdfiles separate on", "shot frames",
             "mdfiles png %s" % picture, "quit"], png, "nwchemmd",
            {"ECCE_PANEL_MODE": "detail", "ECCE_OPEN_PANEL": "NWChem MD Plots"})
        says = [l.split("mdfiles ", 1)[1] for l in text.splitlines()
                if l.startswith("BUILDER: mdfiles ")]
        for want, what in (
                ("plots=1 curves=1 points=5 x=[Time (ps)] y=[Temperature (K)]",
                 "temperature against time first"),
                ("curves=2 points=10 x=[Time (ps)] y=[Value (units in the key)]",
                 "two properties with their own units"),
                ("5 points are not drawn", "a logarithmic axis says what it leaves out"),
                ("curves=2 points=80 x=[Coordinate (nm; rad for an angle)] y=[Energy (kJ/mol)]",
                 "energy against coordinate for two frames"),
                ("plots=2 curves=2 points=84", "a distribution for each frame")):
            check(any(want in l for l in says), what)
        check(says.count("ok") == 2, "the CSV and the picture are written")
        rows = open(csv).read().splitlines() if os.path.exists(csv) else [""]
        check(rows[0].startswith('"Time (ps)","Pressure (Pa)"') and len(rows) == 6,
              "the CSV has units and one row for each frame")
        check(os.path.exists(picture), "the picture exists")
        say("screenshot: %s" % shots.get("panel"))
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()
    failures = bo.failures
    say("FAILED: " + "; ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
