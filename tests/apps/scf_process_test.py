#!/usr/bin/env python3
"""The SCF Process panel on the steps of a water run (ecce-qm, trace true).

    scf_process_test.py --build BUILD

ecceqm.parse's tables of tests/parsers/fixtures/ecceqm/water_scf_trace.qmout are
stored as property files; the script command "scfstep" moves the slider and
plays.  Skips (77) without the binaries, Xvfb or import.
"""
import argparse
import re
import os
import shutil
import subprocess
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
TRACE = os.path.join(REPO, "tests", "parsers", "fixtures", "ecceqm", "water_scf_trace.qmout")


def document(out, key):
    """The property file of one key of the parser's output."""
    part = next(p for p in out.split("END\n") if p.startswith("key: %s\n" % key))
    get = lambda name: re.search(r"^%s:\n(.*?)(?=^\w+:|\Z)" % name, part, re.M | re.S)[1].strip()
    size = get("size").split()
    if len(size) == 1:
        return ('<vector name="%s" rows="%s" units="%s" rowLabel="Orbital" rowLabels="%s">%s</vector>\n'
                % (key, size[0], get("units"), get("rowlabels"), get("values")))
    return table(key, get("units"), get("rowlabels").split(), get("columnlabels").split(),
                 [[float(v) for v in l.split()] for l in get("values").splitlines()], "Component")


def table(name, units, rowlabels, columns, rows, collabel):
    return ('<?xml version="1.0" encoding="UTF-8" standalone="yes" ?>\n'
            '<table columnLabel="%s" columnLabels="%s" columns="%d" name="%s" '
            'rowLabel="Path Point" rowLabels="%s" rows="%d" units="%s">%s</table>\n'
            % (collabel, " ".join(columns), len(columns), name, " ".join(rowlabels),
               len(rows), units, "\n".join("   ".join("%.8f" % v for v in r) for r in rows)))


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

    s = harness.Session(build, "scfprocess", {}, local=True, keep=args.keep)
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
        calc = os.path.join(project, "calc-scf")
        shutil.rmtree(calc, ignore_errors=True)
        shutil.copytree(irc.BASE, calc, symlinks=True)
        props = os.path.join(calc, "Props")
        for name in os.listdir(props):
            if name != "ESCF":
                os.unlink(os.path.join(props, name))
        with open(os.path.join(calc, "Parameters", "chemsys.mvm"), "w") as f:
            f.write(irc.HCN)
        block = open(TRACE).read()
        steps = [l.split() for l in block.splitlines() if l.startswith("step ")]
        out = subprocess.run([sys.executable, os.path.join(REPO, "scripts", "parsers", "ecceqm.parse")],
                             input=block, capture_output=True, text=True, check=True).stdout
        for key, rows in (("SCFSTEPS", "Iteration"), ("SCFLEVELS", "Iteration"), ("SCFLEVELOCC", "Orbital")):
            with open(os.path.join(props, key), "w") as f:
                f.write(document(out, key))
        words = re.search(r"key: SCFEQUATIONS\n.*?values:\n(.*?)\nunits:", out, re.S)[1]
        with open(os.path.join(props, "SCFEQUATIONS"), "w") as f:
            f.write('<?xml version="1.0" encoding="UTF-8" standalone="yes" ?>\n'
                    '<string name="SCFEQUATIONS" units="NA">%s</string>\n' % words)
        n = len(steps)
        text, shots = bo.runScript(
            s, display, env, wrappers, ["-context", "file://" + calc + "/"],
            ["wait 6000", "scfstep state", "scfstep 3", "shot step3", "scfstep 99", "shot last",
             "scfstep 1", "scfstep play", "wait 3000", "scfstep state", "scfstep stop", "wait 1500",
             "scfstep state", "scfstep equations", "shot equations", "quit"],
            png, "scfprocess", {"ECCE_PANEL_MODE": "detail", "ECCE_OPEN_PANEL": "SCF Process"})
        said = re.findall(r"BUILDER: scfstep (\d+) of (\d+) playing=(\d) \| (.*)", text)
        check(len(said) == 9, "the panel answers every command")
        if len(said) == 9:
            check(all(int(t[1]) == n for t in said), "all %d steps are there" % n)
            check(said[0][0] == "1" and "guessed electron density" in said[0][3], "it opens on the first step")
            total = "%.6f" % abs(float(steps[2][8 + 1]))
            check(said[1][0] == "3" and total in said[1][3] and "lower than in the step before" in said[1][3] and
                  "Roothaan" in said[1][3], "step 3 has its energy and says what it does")
            terms = re.findall(r"([+=\u2212]) ?(\u2212 )?(\d+\.\d{6}) \(", said[1][3])
            value = sum(float(v) * (-1 if sign == "\u2212" or minus else 1) for sign, minus, v in terms)
            check(len(terms) == 4 and abs(value - float(steps[2][9])) < 3e-6, "its terms add up to the total")
            check(int(said[2][0]) == n and "last step" in said[2][3], "a step too far shows the last one")
            check(said[4][2] == "1" and int(said[5][0]) > 1, "Play goes on by itself")
            check(said[6][2] == "0" and said[7][:3] == said[6][:3], "and Stop stops it")
            check("Roothaan-Hall equations: FC = SC\u03b5." in said[8][3] and "F = h + J + K." in said[8][3],
                  "Equations shows the equations of the method")
        for name in ("step3", "last", "equations"):
            say("screenshot: %s" % shots.get(name))
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()
    failures = bo.failures
    say("FAILED: " + "; ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
