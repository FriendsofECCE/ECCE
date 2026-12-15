#!/usr/bin/env python3
"""runScript fails on a script line the Builder does not know (#1361).

    tests/apps/script_unknown_command_test.py [--build build-cmake]

A line the Builder does not know is skipped with "unknown command", which
used to leave a test green.  The bad line is made up ("frobnicate"): real
scene-script words such as `display` have since become Builder commands.  The log
parser is checked on canned text; then the Builder runs a bad script (must
raise, naming the line) and a good one (must not).  Exit 77 without Xvfb.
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
from harness import say  # noqa: E402

check = bo.check
H2 = os.path.join(REPO, "data", "client", "examples", "genchem",
                  "molecular-orbitals-of-diatomics", "ecceqm-H2", "stored", "H2")


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", default=os.path.join(REPO, "build-cmake"))
    ap.add_argument("--keep", action="store_true")
    args = ap.parse_args()
    build = os.path.abspath(args.build)
    canned = ("ECCE_BUILDER_SCRIPT: wait 10: ok\n"
              "ECCE_BUILDER_SCRIPT: frobnicate residues 3: unknown command\n"
              "ECCE_VIEWER_SCENE: unknown command: zoomm\n")
    found = bo.unknownCommands(canned)
    check([l for _, l in found] == ["frobnicate residues 3", "unknown command: zoomm"],
          "the log parser finds both languages' unknown lines")
    if not shutil.which("Xvfb") or not shutil.which("import"):
        say("FAILED: " + "; ".join(bo.failures) if bo.failures else "parser only: PASSED")
        return 1 if bo.failures else harness.skip("Xvfb/import missing")
    harness.prerequisites(build, ())
    for exe in bo.GUI:
        if not os.access(os.path.join(build, exe), os.X_OK):
            harness.skip("%s is not built in %s" % (exe, build))
    import xdisplay

    s = harness.Session(build, "unkcmd", {}, local=True, keep=args.keep)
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
        calc = os.path.join(project, "h2")
        shutil.rmtree(calc, ignore_errors=True)
        shutil.copytree(H2, calc, symlinks=True)
        argv = ["-context", "file://" + calc + "/"]

        def run(lines, prefix, **kw):
            return bo.runScript(s, display, env, wrappers, argv, lines, png, prefix, **kw)

        try:
            run(["wait 4000", "frobnicate residues 3", "quit"], "bad")
            check(False, "a bogus line fails runScript")
        except AssertionError as err:
            check("frobnicate residues 3" in str(err) and "ECCE_BUILDER_SCRIPT" in str(err),
                  "a bogus line fails runScript, naming it and the language: %s" % err)
        text, _ = run(["wait 4000", "frobnicate residues 3", "quit"], "allowed",
                      allowUnknown=True)
        check("unknown command" in text, "allowUnknown lets the bogus line through")
        run(["wait 4000", "info", "quit"], "good")
        check(True, "a script of known lines does not raise")
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()
    failures = bo.failures
    say("FAILED: " + "; ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
