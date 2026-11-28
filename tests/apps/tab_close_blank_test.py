#!/usr/bin/env python3
"""Closing one tool tab keeps the window drawn (#1349), headless.

Organizer plus three Viewers; two tabs are closed while ffmpeg records the
Xvfb screen at 30 fps.  Every recorded frame must still hold the tab strip
and a drawn page: no frame may be a near-uniform colour.
"""

import os
import re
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
failures = []


def check(ok, what, log=""):
    print("  %s %s" % ("ok  " if ok else "FAIL", what), flush=True)
    if not ok:
        failures.append(what)
        print("\n".join("      | " + l[-300:] for l in log.splitlines()[-15:]))


import glob


def frameStats(path):
    from PIL import Image
    import numpy as np
    a = np.asarray(Image.open(path).convert("L"), dtype=np.int16)
    vals, counts = np.unique(a, return_counts=True)
    whole = 1.0 - counts.max() / a.size
    bg = vals[counts.argmax()]
    rows = int((np.abs(a - bg) > 2).any(axis=1).sum())
    return whole, rows


def main():
    if not os.path.exists(os.path.join(apps.WRAPPERS, "ecce-organizer")):
        print("SKIP: no ecce-organizer under %s" % apps.WRAPPERS)
        return SKIP
    if not shutil.which("Xvfb") or not shutil.which("ffmpeg"):
        print("SKIP: no Xvfb or ffmpeg")
        return SKIP
    try:
        settings = isolate.apply(apps.INSTALL)
    except isolate.IsolationError as exc:
        print("refusing to run: %s" % exc)
        return 1
    print(isolate.describe(settings), flush=True)
    os.environ["ECCE_NO_REAP"] = "1"
    os.environ["GTK_THEME"] = "Adwaita"
    os.environ.pop("DISPLAY", None)
    work = tempfile.mkdtemp(prefix="tabclose-",
                            dir=os.environ.get("ECCE_REALUSERHOME"))
    data = os.path.join(work, "data")
    project = os.path.join(data, "users", "local", "p")
    os.makedirs(project)
    shutil.copy(PROJECT_META, os.path.join(project, ".ecce-meta"))
    urls = []
    for name in ("LiF-1", "LiF-1-1", "LiF-1-2"):
        shutil.copytree(LIF, os.path.join(project, name), symlinks=True)
        urls.append("file://" + os.path.join(project, name))
    os.environ["ECCE_LOCAL_DATA"] = data
    os.environ["ECCE_TEST_ORGANIZER_NOLAUNCH"] = "1"
    os.environ["ECCE_ONE_PROCESS"] = "1"
    cmds = os.path.join(work, "tabclose.commands")
    open(cmds, "w").write("")
    frames = os.path.join(work, "frames")
    os.makedirs(frames)
    rounds = []

    def send(line, wait):
        with open(cmds, "a") as f:
            f.write(line + "\n")
        time.sleep(wait)

    def record(display, tag, command):
        d = os.path.join(frames, tag)
        os.makedirs(d)
        rec = subprocess.Popen(
            ["ffmpeg", "-loglevel", "error", "-f", "x11grab", "-framerate", "30",
             "-video_size", display.screen.rsplit("x", 1)[0],
             "-i", display.env()["DISPLAY"], os.path.join(d, "f%04d.png")],
            stdin=subprocess.DEVNULL)
        time.sleep(1.5)
        send(command, 3)
        rec.terminate()
        rec.wait()
        rounds.append((tag, sorted(glob.glob(os.path.join(d, "f*.png")))))

    def drive(display):
        time.sleep(15)
        for u in urls:
            send("select " + u, 3)
            send("start CalculationViewer " + u, 25)
        send("tabs", 2)
        record(display, "close-last", "tabclose 3")
        record(display, "close-middle", "tabclose 1")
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
    check(not result.crashed, "the Organizer did not crash", log)
    for l in log.splitlines():
        if "ECCE_TEST_ORGANIZER: tabs" in l:
            print("  | " + l[:400])
    ntabs = max([l.count(":") for l in log.splitlines()
                 if "ECCE_TEST_ORGANIZER: tabs" in l] or [0])
    if not any("Viewer" in l for l in log.splitlines()
               if "ECCE_TEST_ORGANIZER: tabs" in l):
        check(False, "three Viewer tabs opened", "\n".join(
            l for l in log.splitlines() if "ORGANIZER" in l or "iewer" in l
            or "tart" in l)[-3500:])
    for tag, files in rounds:
        check(len(files) > 20, "%s: %d frames recorded" % (tag, len(files)))
        stats = [frameStats(f) for f in files]
        print("  | %s non-background fraction/rows: %s" % (tag, " ".join(
            "%.2f/%d" % s for s in stats)))
        blank = [i for i, (s, b) in enumerate(stats) if s < 0.2 or b < 300]
        check(not blank, "%s: no frame is blank (blank frames: %s)" % (tag, blank))
    keep = os.environ.get("ECCE_TEST_KEEP")
    if not keep:
        shutil.rmtree(work, ignore_errors=True)
    else:
        print("kept " + work)
    print("FAILED: " + ", ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
