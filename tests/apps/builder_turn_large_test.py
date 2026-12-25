#!/usr/bin/env python3
"""Turning a large system by hand draws dots and lines, and in full at rest (#420).

    tests/apps/builder_turn_large_test.py

Counts what is sent to GL, not seconds.  The scene command "handturn" turns
boxes of water with the right mouse button.  Exit status 77 (skip) without
Xvfb or an install.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(os.path.dirname(HERE), "launch")]

import apps  # noqa: E402
import isolate  # noqa: E402
import xdisplay  # noqa: E402

SCENE = """style Ball And Stick
viewall
handturn turn 5
"""
problems = []


def check(ok, what, detail=""):
    print("%s  %s%s" % ("ok  " if ok else "FAIL", what, "" if ok else ": %s" % (detail,)))
    if not ok:
        problems.append(what)


def waterBox(path, molecules):
    side = int(round(molecules ** (1 / 3.0) + 0.5))
    with open(path, "w") as f:
        f.write("%d\nwater\n" % (3 * molecules))
        for i in range(molecules):
            x, y, z = (3.1 * k for k in (i % side, i // side % side, i // side // side))
            f.write("O %.3f %.3f %.3f\nH %.3f %.3f %.3f\nH %.3f %.3f %.3f\n" % (
                x, y, z, x + .957, y, z, x - .24, y + .927, z))


def turn(display, work, molecules):
    """{"turning": counts, "rest": counts}, or None"""
    path = os.path.join(work, "water%d.xyz" % molecules)
    waterBox(path, molecules)
    out = os.path.join(work, "out%d" % molecules)
    os.makedirs(out)
    script = os.path.join(out, "scene")
    with open(script, "w") as f:
        f.write(SCENE)
    result = apps.run(display, "builder", args=("-context", "file://" + path),
                      windowTimeout=120, settle=300,
                      env={"ECCE_VIEWER_SCENE": script, "ECCE_VIEWER_SCENE_OUT": out,
                           "ECCE_TEST_XYZ_UNITS": "angstrom",
                           "LIBGL_ALWAYS_SOFTWARE": "1"})
    written = os.path.join(out, "turn.txt")
    if result.crashed or not os.path.exists(written):
        check(False, "%d waters: the turn ran" % molecules, (result.log or "")[-800:])
        return None
    with open(written) as f:
        lines = f.read().splitlines()
    print("\n".join("      " + line for line in lines))
    return {line.split()[0]: {k: float(v) for k, v in re.findall(r"(\w+) ([\d.]+)", line)}
            for line in lines}


def main():
    if not os.path.exists(os.path.join(apps.WRAPPERS, "ecce-builder")) or \
            not shutil.which("Xvfb"):
        print("SKIP: no ecce-builder under %s, or no Xvfb" % apps.WRAPPERS)
        return 77
    isolate.apply(apps.INSTALL)
    os.environ["ECCE_NO_REAP"] = "1"
    work = tempfile.mkdtemp(prefix="turn-", dir=os.environ.get("ECCE_REALUSERHOME"))
    data = os.path.join(work, "data")
    os.makedirs(os.path.join(data, "users", "local"))
    os.environ["ECCE_LOCAL_DATA"] = data
    xdisplay.SCREEN = "1366x768x24"
    try:
        with xdisplay.Display() as display:
            subprocess.run([os.path.join(apps.INSTALL, "bin", "ecce-gateway-start")],
                           env=display.env(), timeout=180)
            try:
                small, large = turn(display, work, 100), turn(display, work, 4000)
            finally:
                subprocess.run([os.path.join(apps.INSTALL, "bin", "ecce-gateway-stop")],
                               env=display.env(), timeout=60)
    finally:
        shutil.rmtree(work, ignore_errors=True)
    if small:
        check(small["turning"]["full"] == 300 and small["turning"]["batches"] == 0,
              "300 atoms turn with all their facets", small)
        check(small["rest"]["frames"] == 0, "and are not drawn again at rest", small)
    if large:
        t, r = large["turning"], large["rest"]
        check(t["full"] == 0, "12000 atoms: none is drawn in full while turning", t)
        #  A dot below 4 pixels in radius, else a ball of 36 triangles: which
        #  one depends on the size of the window.
        check(t["dots"] + t["triangles"] / 36 == 12000,
              "every atom is there, as a dot or a simple ball", t)
        check(t["lines"] == 16000, "every bond is there, as two half lines", t)
        check(t["batches"] <= 40, "in a few batches", t)
        check(r["full"] >= 12000 and r["dots"] == 0 and r["frames"] == 1,
              "at rest it is drawn once more, in full", r)
    print("%s  turning a large system" % ("FAIL" if problems else "PASS"))
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
