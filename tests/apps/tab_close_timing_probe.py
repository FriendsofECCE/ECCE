#!/usr/bin/env python3
"""#1349 measurement probe: what the window does while a tool tab closes.

Not a pass/fail test -- a measurement.  Three Viewer tabs are opened on one
stored calculation, then:

  1. `tabclose` on a Viewer tab (release(tool, false): moveClient + the tool
     torn down), recorded off the X server with ffmpeg x11grab at 30 fps and
     reported frame by frame as the luminance mean/spread of the client area,
     so a genuinely blank frame is visible as spread ~0;
  2. `towindow` on another Viewer tab (release(tool, true): the SAME
     moveClient, no teardown), recorded the same way.

(1) minus (2) separates the reparent from the teardown.  `paintlog` around
each says which windows on the host painted meanwhile.

Built on refresh_after_viewer_test.py; isolated profile, Xvfb, no real HOME.
"""

import os
import shutil
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps       # noqa: E402
import isolate    # noqa: E402
import xdisplay   # noqa: E402

SKIP = 77
PROJECT_META = os.path.join(HERE, "..", "..", "tools", "screenshots", "data",
                            "project.ecce-meta")
LIF = os.path.join(HERE, "..", "..", "data", "client", "examples", "genchem",
                   "molecular-orbitals-of-diatomics", "ecceqm-LiF", "stored", "LiF")


def main():
    if not os.path.exists(os.path.join(apps.WRAPPERS, "ecce-organizer")):
        print("SKIP: no ecce-organizer under %s" % apps.WRAPPERS)
        return SKIP
    if not shutil.which("Xvfb") or not shutil.which("ffmpeg"):
        print("SKIP: no Xvfb or no ffmpeg")
        return SKIP
    settings = isolate.apply(apps.INSTALL)
    print(isolate.describe(settings), flush=True)
    os.environ["ECCE_NO_REAP"] = "1"
    os.environ["GTK_THEME"] = "Adwaita"
    os.environ.pop("DISPLAY", None)
    work = tempfile.mkdtemp(prefix="tabclosetiming-",
                            dir=os.environ.get("ECCE_REALUSERHOME"))
    data = os.path.join(work, "data")
    project = os.path.join(data, "users", "local", "p")
    os.makedirs(project)
    shutil.copy(PROJECT_META, os.path.join(project, ".ecce-meta"))
    for n in ("LiF-1", "LiF-2", "LiF-3"):
        shutil.copytree(LIF, os.path.join(project, n), symlinks=True)
    urls = ["file://" + os.path.join(project, n)
            for n in ("LiF-1", "LiF-2", "LiF-3")]
    a = urls[0]
    os.environ["ECCE_LOCAL_DATA"] = data
    os.environ["ECCE_TIMING"] = "1"
    os.environ["ECCE_ONE_PROCESS"] = "1"
    cmds = os.path.join(work, "probe.commands")
    open(cmds, "w").write("")
    out = os.environ.get("ECCE_PROBE_OUT", work)

    def send(line, wait):
        with open(cmds, "a") as f:
            f.write(line + "\n")
        time.sleep(wait)

    def record(display, name, seconds):
        path = os.path.join(out, name + ".mkv")
        return subprocess.Popen(
            ["ffmpeg", "-y", "-loglevel", "error", "-f", "x11grab",
             "-framerate", "30", "-video_size", xdisplay.SCREEN.rsplit("x", 1)[0],
             "-i", ":%d" % display.number, "-t", str(seconds),
             "-c:v", "ffv1", path]), path

    def drive(display):
        time.sleep(15)
        send("select " + a, 3)
        for u in urls:
            send("start CalculationViewer " + u, 30)
        send("tabs", 2)
        send("tabsel", 2)
        # (1) the close path
        send("paintlog on", 1)
        proc, path = record(display, "close", 10)
        time.sleep(2.5)
        send("tabclose 3", 0)
        print("MARK close sent at ~2.5 s into %s" % path, flush=True)
        proc.wait(timeout=60)
        send("paintlog", 2)
        send("tabs", 2)
        # (2) the same moveClient, no teardown
        send("paintlog on", 1)
        proc, path = record(display, "towindow", 10)
        time.sleep(2.5)
        send("towindow 2", 0)
        print("MARK towindow sent at ~2.5 s into %s" % path, flush=True)
        proc.wait(timeout=60)
        send("paintlog", 2)
        send("tabs", 2)

    with xdisplay.Display() as display:
        subprocess.run([os.path.join(apps.INSTALL, "bin", "ecce-gateway-start")],
                       env=display.env(), timeout=180)
        try:
            result = apps.run(display, "organizer", windowTimeout=60, settle=10,
                              env={"ECCE_TEST_ORGANIZER": cmds}, inspect=drive)
        finally:
            subprocess.run([os.path.join(apps.INSTALL, "bin", "ecce-gateway-stop")],
                           env=display.env(), timeout=120)
    log = result.log or ""
    open(os.path.join(out, "organizer.log"), "w").write(log)
    for l in log.splitlines():
        if "ECCE_TEST_ORGANIZER:" in l:
            print("  | " + l[:900])
    print("recordings and log under %s" % out, flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
