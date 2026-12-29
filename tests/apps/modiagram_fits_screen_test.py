#!/usr/bin/env python3
"""The MO Diagram's floating window fits a 1366x768 screen (#1578).

The MO Diagram asks for 1400x950; a floating pane that takes that unchanged
opens with its lower edge and resize corner off a student laptop's screen.
On a 1366x768 Xvfb this opens the ECCE-QM O2 example (General Chemistry
diatomics) in the Viewer with the MO Diagram panel, and measures every new
top-level window with xwininfo: the one titled "MO Diagram" must lie on the
screen with room for a title bar (TITLE_ALLOWANCE, as smallscreen_test.py).
The Builder's "layout" hook confirms the pane is floating.

Same installed tree and isolation as orca_mo_test.py (ECCE_TEST_HOME,
ECCE_TEST_WRAPPERS).  Exit 77 (skip) without an install or Xvfb.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)

import apps                   # noqa: E402
import isolate                # noqa: E402
import orca_mo_test as base   # noqa: E402
import xdisplay               # noqa: E402

O2 = os.path.join(REPO, "data", "client", "examples", "genchem",
                  "molecular-orbitals-of-diatomics", "ecceqm-O2_paired_orbitals",
                  "stored", "O2_paired_orbitals")
SCREEN = (1366, 768)
TITLE_ALLOWANCE = 36
PANEL = "MO Diagram"


def geometry(display, wid):
    info = subprocess.run(["xwininfo", "-display", display.name, "-id", wid],
                          capture_output=True, text=True, timeout=20).stdout
    geo = dict(re.findall(r"(Absolute upper-left [XY]|Width|Height):"
                          r"\s+(-?\d+)", info))
    if len(geo) != 4:
        return None
    return (int(geo["Absolute upper-left X"]), int(geo["Absolute upper-left Y"]),
            int(geo["Width"]), int(geo["Height"]))


def main():
    if not os.path.exists(os.path.join(apps.WRAPPERS, "ecce-builder")):
        print("SKIP: no ecce-builder under %s" % apps.WRAPPERS)
        return 77
    if not shutil.which("Xvfb") or not shutil.which("xwininfo"):
        print("SKIP: no Xvfb or xwininfo")
        return 77
    isolate.apply(apps.INSTALL)
    os.environ["ECCE_NO_REAP"] = "1"
    os.environ["GTK_THEME"] = "Adwaita"
    work = tempfile.mkdtemp(prefix="modiagram-fits-",
                            dir=os.environ.get("ECCE_REALUSERHOME"))
    data = os.path.join(work, "data")
    os.makedirs(os.path.join(data, "users", "local"))
    os.environ["ECCE_LOCAL_DATA"] = data
    xdisplay.SCREEN = "%dx%dx24" % SCREEN
    failures = []
    try:
        with xdisplay.Display() as display:
            subprocess.run([os.path.join(apps.INSTALL, "bin",
                                         "ecce-gateway-start")],
                           env=display.env(), timeout=180)
            url = base.makeCalc(data, "o2", source=O2)
            out = os.path.join(work, "run")
            os.makedirs(out)
            script = os.path.join(out, "scene")
            with open(script, "w") as handle:
                handle.write("hold 3\nlayout lay\n")
            layout = os.path.join(out, "lay.txt")
            seen = {}

            def inspect(disp):
                for wid, title in disp.windows():
                    if PANEL in (title or ""):
                        seen[title] = geometry(disp, wid)
                return True

            res = apps.run(display, "builder", args=("-context", url),
                           windowTimeout=120, settle=90,
                           ready=lambda: os.path.exists(layout),
                           inspect=inspect,
                           env={"ECCE_OPEN_PANEL": PANEL,
                                "ECCE_VIEWER_SCENE": script,
                                "ECCE_VIEWER_SCENE_OUT": out,
                                "ECCE_VIEWER_SCENE_HOLD": "60",
                                "ECCE_TEST_DIALOG_CLOSE": "1"})
            lay = open(layout).read() if os.path.exists(layout) else ""
            floating = re.search(r"^pane %s .*float=1" % re.escape(PANEL),
                                 lay, re.M)
            if res.crashed:
                failures.append("the Builder crashed (%s)" % res.signalName)
            elif not floating:
                failures.append("the %s pane is not floating:\n%s"
                                % (PANEL, lay or "(no layout written)"))
            elif not seen or None in seen.values():
                failures.append("no top-level window titled %r was measured"
                                % PANEL)
            for title, geo in seen.items():
                if not geo:
                    continue
                x, y, w, h = geo
                right, bottom = x + w, y + h + TITLE_ALLOWANCE
                fits = x >= 0 and y >= 0 and right <= SCREEN[0] and \
                    bottom <= SCREEN[1]
                print("%s \"%s\" is %dx%d at +%d+%d: with a title bar it ends "
                      "at %dx%d on a %dx%d screen" % (
                          "ok   " if fits else "FAIL ", title, w, h, x, y,
                          right, bottom, SCREEN[0], SCREEN[1]))
                if not fits:
                    failures.append("\"%s\" leaves the screen" % title)
            if failures:
                print((res.log or "")[-1500:])
    finally:
        shutil.rmtree(work, ignore_errors=True)
    for f in failures:
        print("FAIL  " + f)
    print("FAILED" if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
