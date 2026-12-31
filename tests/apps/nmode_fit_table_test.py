#!/usr/bin/env python3
"""Vibrational Frequencies in a Viewer too low for the spectrum shows the
table (#1568).

    tests/apps/nmode_fit_table_test.py [--build build-cmake] [--png DIR]

CO from the General Chemistry diatomics example, list + detail layout.
"Too low" is the panel's own rule: the height its other controls leave for
the spectrum ("room", reported by vibvisible) is under 110 px.  How low a
given window is depends on the desktop (a window manager's title bar, the
theme), so the Viewer is made lower step by step from 1000 x 635 on a
1366 x 768 screen, and every step is checked against the rule:

  * room >= 110 px shows the spectrum, room < 110 px the Table page, at least
    one step is low by the rule, and on the first low step the C-O stretch is
    seen without a click or a scroll; the remembered NMode/View choice is not
    changed by any of that;
  * a Viewer of 1920 x 1080 opens on the Spectrum page;
  * a Viewer opened low and then enlarged to 1920 x 1080 shows the spectrum
    again.

The Builder is driven by its own script hooks ("framesize", "vibvisible").
Exit status 77 (skip) without Xvfb, import or the built binaries.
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
import ecceqm_vib_builder_test as vib  # noqa: E402
import harness  # noqa: E402
from harness import say  # noqa: E402

CO = os.path.join(REPO, "data", "client", "examples", "genchem",
                  "molecular-orbitals-of-diatomics", "ecceqm-CO", "stored", "CO")
check = bo.check
MODE = {"ECCE_PANEL_MODE": "detail", "ECCE_OPEN_PANEL": "Vibrational Frequencies"}


def stretch():
    """The C-O stretch as the table writes it, from the stored VIBFREQ."""
    text = open(os.path.join(CO, "Props", "VIBFREQ")).read()
    values = re.search(r"<vector[^>]*>([^<]*)<", text).group(1).split()
    return "%.1f" % max(float(v) for v in values)


#  Heights tried, highest first; the rule's threshold for falling back.
HEIGHTS = (635, 600, 560, 520)
ROOM = 110


def views(text):
    return re.findall(r"BUILDER: vibvisible view=(\S+) pane (\d+)x(\d+) room=(-?\d+) freqs=(.*)",
                      text)


def remembered(s):
    """The NMode/View entry of wxbuilder.ini, or None."""
    ini = os.path.join(s.state, ".ECCE", "wxbuilder.ini")
    if not os.path.exists(ini):
        return None
    section = ""
    for line in open(ini).read().splitlines():
        if line.startswith("["):
            section = line.strip()
        elif section == "[NMode]" and line.startswith("View="):
            return line.split("=", 1)[1].strip()
    return None


def lowCase(s, display, env, wrappers, png, url, freq):
    say("1000 x %s on 1366 x 768" % " / ".join(str(h) for h in HEIGHTS))
    vib.forgetView(s)
    steps = ["wait 4000"]
    for h in HEIGHTS:
        steps += ["framesize 1000 %d" % h, "wait 2500", "vibvisible"]
    text, _ = bo.runScript(s, display, env, wrappers, ["-context", url],
                           steps + ["shot low", "quit"], png, "low", MODE)
    got = views(text)
    if not check(len(got) == len(HEIGHTS), "the panel answered vibvisible at every height"):
        say(text[-1500:])
        return False
    ok = True
    for h, (view, w, ph, room, freqs) in zip(HEIGHTS, got):
        want = "table" if int(room) < ROOM else "spectrum"
        ok &= check(view == want, "1000 x %d (pane %sx%s, room %s px) shows the %s (got %s)"
                    % (h, w, ph, room, want, view))
    low = [g for g in got if int(g[3]) < ROOM]
    if not check(low, "a step is low by the panel's rule (rooms %s)"
                 % ", ".join(g[3] for g in got)):
        return False
    ok &= check(freq in low[0][4].split(), "%s cm-1 is seen without a click (room %s px, seen: '%s')"
                % (freq, low[0][3], low[0][4]))
    ok &= check(remembered(s) in (None, "9740"),
                "the remembered NMode/View is not set to Table (%s)" % remembered(s))
    return ok


def bigCases(s, display, env, wrappers, png, url):
    say("1920 x 1080")
    vib.forgetView(s)
    text, _ = bo.runScript(s, display, env, wrappers, ["-context", url],
                           ["wait 4000", "framesize 1920 1080", "wait 3000", "vibvisible",
                            "shot big", "quit"], png, "big", MODE)
    got = views(text)
    ok = check(bool(got) and got[-1][0] == "spectrum",
               "a maximised Viewer shows the spectrum (%s)" % (str(got[-1][:4]) if got else "no answer"))

    say("1000 x %d, then 1920 x 1080" % HEIGHTS[-1])
    vib.forgetView(s)
    text, _ = bo.runScript(s, display, env, wrappers, ["-context", url],
                           ["wait 4000", "framesize 1000 %d" % HEIGHTS[-1], "wait 3000",
                            "vibvisible", "framesize 1920 1080", "wait 3000", "vibvisible",
                            "shot grown", "quit"], png, "grown", MODE)
    got = views(text)
    if not check(len(got) == 2, "the panel answered vibvisible twice"):
        say(text[-1500:])
        return False
    ok &= check(int(got[0][3]) < ROOM, "1000 x %d is low by the panel's rule (room %s px)"
                % (HEIGHTS[-1], got[0][3]))
    ok &= check(got[0][0] == "table" and got[1][0] == "spectrum",
                "low shows the table, enlarged the spectrum again (%s, %s)"
                % (str(got[0][:4]), str(got[1][:4])))
    return ok


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", default=os.path.join(REPO, "build-cmake"))
    ap.add_argument("--png")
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

    s = harness.Session(build, "nmodefit", {}, local=True)
    png = args.png or os.path.join(s.state, "png")
    os.makedirs(png, exist_ok=True)
    for exe in bo.GUI:
        harness.link(os.path.join(build, exe), os.path.join(s.home, "bin", exe))
    wrappers = os.path.join(s.state, "wrappers")
    shutil.rmtree(wrappers, ignore_errors=True)
    shutil.copytree(os.path.join(build, "wrappers"), wrappers)
    for entry in os.listdir(wrappers):
        os.chmod(os.path.join(wrappers, entry), 0o755)
    freq = stretch()
    display = None
    try:
        if not s.services(True):
            check(False, "services came up")
            return 1
        project = os.path.join(s.localData(), "users", "local", "qm")
        os.makedirs(project, exist_ok=True)
        shutil.copy(bo.PROJECT_META, os.path.join(project, ".ecce-meta"))
        calc = os.path.join(project, "CO")
        shutil.copytree(CO, calc)
        url = "file://" + calc + "/"
        for screen, case in (("1366x768x24", lowCase), ("1920x1080x24", bigCases)):
            xdisplay.SCREEN = screen
            display = xdisplay.Display().__enter__()
            env = s.env({"DISPLAY": display.name, "GTK_THEME": "Adwaita",
                         "PATH": wrappers + os.pathsep + s.env()["PATH"]})
            if case is lowCase:
                case(s, display, env, wrappers, png, url, freq)
            else:
                case(s, display, env, wrappers, png, url)
            display.__exit__(None, None, None)
            display = None
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()
    failures = bo.failures
    say("FAILED: " + "; ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
