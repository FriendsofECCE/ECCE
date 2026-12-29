#!/usr/bin/env python3
"""A click in the Builder's Properties list selects the row clicked (#965).

The list scrolls once a calculation has more property panels than fit in
the share of the column it gets, and a click then selected the row below
the one under the pointer.  The clicks here go through the X server
(xdotool) at the row rectangles the Builder itself reports ("ptree" writes
one "row x y w h <text>" line per row in screen pixels), so what is tested
is the real hit test on a scrolled list, not a hook.

Exit 77 (skip) without Xvfb, xdotool, the built Builder or the fixture.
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
import fixture    # noqa: E402
import isolate    # noqa: E402
import xdisplay   # noqa: E402
from orca_mo_test import makeCalc   # noqa: E402

SKIP = 77
STEPS = 8            # rows clicked or wheel turns, one per "ptree" after the first
#  ECCE_LIST_SEQUENCE="MOs,Surfaces,MOs" (or --sequence ...): click these rows in this order
#  instead (no wheel step), and check the orbital panel's mode too (#965).
if "--sequence" in sys.argv:
    os.environ["ECCE_LIST_SEQUENCE"] = sys.argv[sys.argv.index("--sequence") + 1]
SEQUENCE = [x for x in os.environ.get("ECCE_LIST_SEQUENCE", "").split(",") if x]
if SEQUENCE:
    STEPS = len(SEQUENCE)
failures = []


def check(ok, what, detail=""):
    print("%s %s%s" % ("ok   " if ok else "FAIL ", what,
                       ("\n      " + str(detail)) if (detail and not ok) else ""))
    if not ok:
        failures.append(what)
    return ok


def readTree(path):
    """{'rows': [(name, x, y, w, h)], 'sel': str, 'win': str}"""
    out = {"rows": [], "sel": "", "win": ""}
    if not os.path.exists(path):
        return None
    for line in open(path):
        f = line.split()
        if not f:
            continue
        if f[0] == "row" and len(f) >= 6:
            out["rows"].append((" ".join(f[5:]), int(f[1]), int(f[2]),
                                int(f[3]), int(f[4])))
        elif f[0] == "treewin":
            out["win"] = line.strip()
        elif f[0] == "mopanel":
            out["mo"] = f[1] if len(f) > 1 else ""
        elif f[0] == "tree":
            out["sel"] = line.split(None, 1)[1].strip() if len(f) > 1 else ""
    return out


def glide(env, x, y):
    """Move the pointer to x, y in small steps, as a hand does.  A jump
    skips the motion over the list that makes GTK take down the tooltip of
    the row clicked last; that tooltip (two lines for Surfaces) lies over
    the rows below it, so a press there went to the tooltip, not the list."""
    loc = subprocess.run(["xdotool", "getmouselocation"], env=env,
                         capture_output=True, text=True).stdout.split()
    try:
        px, py = int(loc[0].split(":")[1]), int(loc[1].split(":")[1])
    except (IndexError, ValueError):
        px, py = x, y
    for k in range(1, 21):
        subprocess.run(["xdotool", "mousemove", str(px + (x - px) * k // 20),
                        str(py + (y - py) * k // 20)], env=env,
                       stderr=subprocess.DEVNULL)
        time.sleep(0.02)
    time.sleep(0.2)


def stuck(out):
    """A step with no answer: say whether the Builder still runs and where its
    threads are, since "selected '?'" alone cannot tell a hang from a crash."""
    key = ("ECCE_VIEWER_SCENE_OUT=" + out).encode()
    for pid in os.listdir("/proc"):
        if not pid.isdigit():
            continue
        try:
            with open("/proc/%s/environ" % pid, "rb") as f:
                if key not in f.read().split(b"\0"):
                    continue
            exe = os.path.basename(os.readlink("/proc/%s/exe" % pid))
            with open("/proc/%s/stat" % pid) as f:
                state = f.read().rsplit(")", 1)[1].split()[0]
        except OSError:
            continue
        print("      no answer: pid %s %s state %s" % (pid, exe, state))
        if exe.startswith(("python", "bash", "sh", "dash")) or not shutil.which("gdb"):
            continue
        try:
            bt = subprocess.run(["gdb", "-batch", "-p", pid, "-ex", "set pagination off",
                                 "-ex", "thread apply all bt 40"],
                                capture_output=True, text=True, timeout=120).stdout
        except subprocess.TimeoutExpired:
            bt = "gdb timed out"
        for line in bt.splitlines()[:400]:
            print("      | " + line)


def waitFor(path, deadline):
    while time.time() < deadline:
        if os.path.exists(path) and os.path.getsize(path) > 0:
            time.sleep(0.4)
            return readTree(path)
        time.sleep(0.3)
    return None


def main():
    if not os.path.exists(os.path.join(apps.WRAPPERS, "ecce-builder")):
        print("SKIP: no ecce-builder under %s" % apps.WRAPPERS)
        return SKIP
    for tool in ("Xvfb", "xdotool"):
        if not shutil.which(tool):
            print("SKIP: no %s" % tool)
            return SKIP
    try:
        settings = isolate.apply(apps.INSTALL)
    except isolate.IsolationError as exc:
        print("refusing to run: %s" % exc)
        return 1
    print(isolate.describe(settings))
    os.environ["ECCE_NO_REAP"] = "1"
    os.environ["GTK_THEME"] = "Adwaita"
    work = tempfile.mkdtemp(prefix="proplist-",
                            dir=os.environ.get("ECCE_REALUSERHOME"))
    data = os.path.join(work, "data")
    os.makedirs(os.path.join(data, "users", "local"))
    os.environ["ECCE_LOCAL_DATA"] = data
    #  A short screen: the list gets a share of the column, so with every
    #  property panel listed it scrolls, which is the case that failed.
    xdisplay.SCREEN = "1280x700x24"
    #  A sequence checks what a click does, not reaching a row: a tall
    #  screen keeps every row inside the list.
    if SEQUENCE:
        xdisplay.SCREEN = os.environ.get("ECCE_LIST_SCREEN", "1600x1400x24")
    try:
        url = makeCalc(data, "proplist")
        out = os.path.join(work, "run")
        #  "shot sN" is the handshake: the Builder writes sN.ready and
        #  waits for sN.go, which is when the click goes in.
        scene = "hold 4\nptree p0\n"
        for i in range(1, STEPS + 1):
            scene += "shot s%d\nptree p%d\n" % (i, i)
        scene += "hold 2\n"
        clicked = []
        modes = []
        panels = set()

        def clicker(disp):
            env = dict(os.environ, DISPLAY=disp.name)
            state = waitFor(os.path.join(out, "p0.txt"), time.time() + 180)
            if state is None:
                return
            ownWindow = set()
            for line in open(os.path.join(out, "p0.txt")):
                if line.startswith("entry "):
                    panels.add(line.split("/", 1)[1].strip())
                elif line.startswith("ownwindow "):
                    ownWindow.add(line.split(None, 1)[1].strip())
            #  A panel in a window of its own (MO Diagram, 1400x950) covers
            #  this short screen, list included, so no later click reaches
            #  the list: its row is not one to click.
            panels.difference_update(ownWindow)
            #  Half the steps after a wheel scroll in the list, which is
            #  how a user reaches a row the list does not show.
            for n in range(1, STEPS + 1):
                #  Only a row drawn inside the tree can be clicked: the
                #  rectangles of a scrolled list run past its bottom edge.
                f = state["win"].split()
                top, height = int(f[2]), int(f[4])
                #  Headings carry no panel, so a click on one opens or
                #  closes the group instead of selecting: not this check.
                others = [r for r in state["rows"]
                          if r[0] != state["sel"] and r[0] in panels]
                rows = [r for r in others
                        if r[2] >= top and r[2] + r[4] <= top + height]
                #  A wheel scroll instead of a click: the next step clicks on
                #  the rows as the list draws them after it.  Also when the
                #  few rows a low list shows are headings.
                if not SEQUENCE and (n == 3 or not rows):
                    below = [r for r in others if r[2] + r[4] > top + height]
                    button = "5" if n == 3 or below else "4"
                    ready = os.path.join(out, "s%d.ready" % n)
                    end = time.time() + 120
                    while not os.path.exists(ready) and time.time() < end:
                        time.sleep(0.3)
                    subprocess.run(["xdotool", "mousemove",
                                    str(int(f[1]) + 30), str(int(f[2]) + 40),
                                    "click", button, "click", button], env=env,
                                   stderr=subprocess.DEVNULL)
                    time.sleep(1.5)
                    open(os.path.join(out, "s%d.go" % n), "w").close()
                    state = waitFor(os.path.join(out, "p%d.txt" % n),
                                    time.time() + 60)
                    if state is None:
                        stuck(out)
                        break
                    print("      after the wheel: %s" % state["win"])
                    for r in state["rows"]:
                        print("      wheel row %-26s %4d %4d %3dx%-3d" % r)
                    continue
                if SEQUENCE:
                    #  The click goes to the row's middle, which must lie in
                    #  the tree: past its edge it lands on the MO grid.
                    rows = [r for r in state["rows"]
                            if r[0] == SEQUENCE[n - 1]
                            and top <= r[2] + r[4] // 2 < top + height]
                    if not rows:
                        clicked.append((SEQUENCE[n - 1],
                                        "not inside the tree: " + state["win"]))
                        break
                name, x, y, w, h = rows[(n - 1) % len(rows)]
                print("      step %d: click %r at %d %d in %s"
                      % (n, name, x + 10, y + h // 2, state["win"]))
                ready = os.path.join(out, "s%d.ready" % n)
                end = time.time() + 120
                while not os.path.exists(ready) and time.time() < end:
                    time.sleep(0.3)
                if os.environ.get("ECCE_LIST_SHOT"):
                    f = state["win"].split()
                    subprocess.run(["import", "-display", disp.name,
                                    "-window", "root", "-crop",
                                    "%sx%s+%s+%s" % (f[3], f[4], f[1], f[2]),
                                    "+repage",
                                    os.environ["ECCE_LIST_SHOT"] + "-%d.png" % n],
                                   check=False)
                while not os.path.exists(ready) and time.time() < end:
                    time.sleep(0.3)
                #  Press and release apart, as a hand does: the panel the
                #  press opens relays the column out in between.
                glide(env, x + 10, y + h // 2)
                subprocess.run(["xdotool", "mousemove", str(x + 10),
                                str(y + h // 2), "mousedown", "1"], env=env,
                               stderr=subprocess.DEVNULL)
                time.sleep(float(os.environ.get("ECCE_CLICK_HOLD", "0.0")))
                subprocess.run(["xdotool", "mouseup", "1"], env=env,
                               stderr=subprocess.DEVNULL)
                time.sleep(1.5)
                open(os.path.join(out, "s%d.go" % n), "w").close()
                state = waitFor(os.path.join(out, "p%d.txt" % n),
                                time.time() + 60)
                if state is None:
                    stuck(out)
                    clicked.append((name, "?"))
                    break
                clicked.append((name, state["sel"]))
                print("      step %d: selected %r, %s" % (n, state["sel"], state["win"]))
                if SEQUENCE:
                    modes.append((name, state.get("mo", "")))

        os.makedirs(out, exist_ok=True)
        script = os.path.join(out, "scene")
        open(script, "w").write(scene)
        with xdisplay.Display() as display:
            log = []
            apps.startServices(display, log)
            try:
                fixture.ensureRealUserAccount()
                restore = fixture.settleUpgradeNotices()
                try:
                    result = apps.run(
                        display, "builder", args=("-context", url),
                        windowTimeout=120, settle=20, inspect=clicker,
                        env={"ECCE_PANEL_MODE": "detail",
                             "ECCE_OPEN_PANEL": "MOs",
                             "ECCE_VIEWER_SCENE": script,
                             "ECCE_VIEWER_SCENE_OUT": out,
                             "ECCE_TEST_DIALOG_CLOSE": "1",
                             "ECCE_TRANSPARENCY_FALLBACK_MS": "0",
                             "ECCE_DEBUG_PANELS": "1",
                             # #1594: the crash's own stack, from gdb, with
                             # a GTK critical stopping where it is raised.
                             "ECCE_TEST_GDB": os.environ.get("ECCE_TEST_GDB", "1"),
                             "ECCE_GDB_DEBUGINFOD": "off",
                             "ECCE_GDB_LOG": os.path.join(out, "gdb.txt"),
                             "G_DEBUG": "fatal-criticals"})
                finally:
                    restore()
            finally:
                apps.stopServices(display)
        first = readTree(os.path.join(out, "p0.txt"))
        if not check(first is not None, "the Properties list reported its rows",
                     (result.log or "")[-1500:]):
            return 1
        print("      p0.txt:\n" + "".join("      | " + l for l in open(os.path.join(out, "p0.txt"))))
        for name, x, y, w, h in first["rows"]:
            print("      row %-28s %4d %4d %3dx%-3d" % (name, x, y, w, h))
        check(len(clicked) >= (len(SEQUENCE) or 4), "clicks were made", clicked)
        for name, mode in modes:
            if name in ("MOs", "Surfaces"):
                check(mode == name, "after a click on %r the orbital panel "
                      "is in %r mode" % (name, name), "mode %r" % mode)
        for name, got in clicked:
            check(got == name, "a click on %r selects %r" % (name, name),
                  "selected %r" % got)
        #  Each press the list received: a missing one went to another window.
        if failures:
            for line in (result.log or "").splitlines():
                if "[PANELS] list click" in line:
                    print("      " + line.strip())
            print("      Builder exit %s%s; its last output:"
                  % (result.returncode, " (crashed)" if result.crashed else ""))
            for line in (result.log or "").splitlines()[-60:]:
                print("      > " + line)
        gdbLog = os.path.join(out, "gdb.txt")
        if failures and os.path.exists(gdbLog):
            print("      gdb (%s):" % gdbLog)
            for line in open(gdbLog, errors="replace").read().splitlines()[:1500]:
                print("      | " + line)
    finally:
        shutil.rmtree(work, ignore_errors=True)
    print("FAILED: " + ", ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
