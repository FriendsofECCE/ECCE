#!/usr/bin/env python3
"""Organizer desk after the main window is minimized and restored (#1339), headless.

One-process mode with tabs. A stored calculation is selected, the main window
is minimized, the desk changes while it is off screen (another calculation is
selected; the selected one's state changes), the window is restored, and the
desk must be on screen again: `desk` reports its wx size, its GTK allocation
and the pixels the X server shows in it (one colour = nothing drawn).

Xvfb has no window manager, so Iconize() does nothing there. The test does
what a window manager does on minimize and restore instead: another X client
unmaps the main window and later maps it again. GTK takes an unmap it did not
ask for as iconified, so wx sees the same iconize events as on a desktop;
`mainwindow` must say iconized=1 in between.

Each command's reply is awaited, and a failed one fails the test; the change
must be seen while the window is still minimized (the state notice applied,
the folder reloaded, `desk` naming the new node) before it is restored.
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
from xminimize import WindowManager   # noqa: E402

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


def mainWindow(display):
    """The largest viewable top-level window: the tab host (the Organizer's
    own frame and the gateway's are hidden). Checked afterwards against the
    xid `mainwindow` reports."""
    best, area = None, 0
    for wid, _title in display.windows():
        out = subprocess.run(["xwininfo", "-display", display.name, "-id", wid],
                             stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                             timeout=20).stdout.decode("utf-8", "replace")
        if "IsViewable" not in out:
            continue
        w = re.search(r"Width:\s+(\d+)", out)
        h = re.search(r"Height:\s+(\d+)", out)
        if w and h and int(w.group(1)) * int(h.group(1)) > area:
            best, area = wid, int(w.group(1)) * int(h.group(1))
    return best


def setLayout(preset):
    """Preferences > Windows and tabs; the Organizer reads it at its start."""
    prefs = os.path.join(os.environ["ECCE_REALUSERHOME"], ".ECCE", "EcceGlobal")
    os.makedirs(os.path.dirname(prefs), exist_ok=True)
    lines = []
    if os.path.exists(prefs):
        lines = [l for l in open(prefs) if not l.startswith("WindowsAndTabs.")]
    with open(prefs, "w") as out:
        out.writelines(lines + ["WindowsAndTabs.Layout:\t%s\n" % preset])


def main():
    if not os.path.exists(os.path.join(apps.WRAPPERS, "ecce-organizer")):
        print("SKIP: no ecce-organizer under %s" % apps.WRAPPERS)
        return SKIP
    if not shutil.which("Xvfb") or not shutil.which("xwininfo"):
        print("SKIP: no Xvfb or xwininfo")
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
    work = tempfile.mkdtemp(prefix="deskrestore-",
                            dir=os.environ.get("ECCE_REALUSERHOME"))
    data = os.path.join(work, "data")
    project = os.path.join(data, "users", "local", "p")
    os.makedirs(project)
    shutil.copy(PROJECT_META, os.path.join(project, ".ecce-meta"))
    for name in ("LiF-1", "LiF-1-1"):
        shutil.copytree(LIF, os.path.join(project, name), symlinks=True)
    a = "file://" + os.path.join(project, "LiF-1-1")
    b = "file://" + os.path.join(project, "LiF-1")
    proj = "file://" + project
    os.environ["ECCE_LOCAL_DATA"] = data
    os.environ["ECCE_ONE_PROCESS"] = "1"
    cmds = os.path.join(work, "restore.commands")
    open(cmds, "w").write("")
    host = {}
    state = {"sent": 0}

    def complete():
        # A reply is written in several pieces and read in arbitrary chunks:
        # only lines already ended by a newline are whole.
        log = display_.appLog()
        return log[:log.rfind("\n") + 1]

    def ask(line, timeout=30):
        """Send a command and wait for its reply; None on a timeout."""
        name = line.split(" ", 1)[0]
        tag = "ECCE_TEST_ORGANIZER: %s: " % line
        before = complete().count(tag)
        with open(cmds, "a") as f:
            f.write(line + "\n")
        end = time.time() + timeout
        while time.time() < end:
            log = complete()
            if log.count(tag) > before:
                return log.rsplit(tag, 1)[1].split("\n", 1)[0]
            time.sleep(0.3)
        check(False, "%s answered within %d s" % (name, timeout))
        return None

    def must(line, want="ok"):
        got = ask(line)
        check(got == want, "%s: %s" % (line.split(" ", 1)[0], got))
        return got == want

    def until(line, test, what, timeout=30):
        end = time.time() + timeout
        got = None
        while time.time() < end:
            got = ask(line)
            if got is not None and test(got):
                check(True, what)
                return got
            time.sleep(0.5)
        check(False, "%s (last: %s)" % (what, got))
        return got

    def minimized(why):
        got = ask("mainwindow")
        check(got is not None and " iconized=1 " in got,
              "still minimized %s: %s" % (why, (got or "")[:160]))

    def deskNode(url, why):
        until("desk", lambda d: " node=" in d and
              d.split(" node=", 1)[1].split(" ", 1)[0].rstrip("/") == url.rstrip("/"),
              "desk rebuilt for %s while minimized (%s)" % (url.rsplit("/", 1)[-1], why))
        laidOut(why)

    def laidOut(why):
        """wxGTK gives a minimized window no client area; the desk was then
        laid out at 0x0 and stayed so after the restore."""
        d = ask("desk") or ""
        m = re.match(r"desk (\d+)x(\d+) shown=\d splitter=(\d+)x(\d+)", d)
        check(m is not None and min(int(v) for v in m.groups()) > 100,
              "desk keeps its size while minimized (%s): %s" % (why, d[:60]))

    def onScreen(what):
        """After a restore: the desk has its size, a GTK allocation and pixels."""
        d = ask("desk")
        m = re.match(r"desk (\d+)x(\d+) shown=(\d) splitter=(\d+)x(\d+) .*"
                     r"alloc=(\d+)x(\d+) px=b(\d+)/d(\d+)", d or "")
        if not m:
            check(False, "desk reply parses (%s): %s" % (what, (d or "")[:200]))
            return
        print("  | desk %s: %s" % (what, d[:300]), flush=True)
        w, h, shown, sw, sh, aw, ah, black, top = (int(m.group(k)) for k in range(1, 10))
        check(shown == 1 and w * 2 >= sw and h * 2 >= sh,
              "desk %s: shown, %dx%d in the splitter %dx%d" % (what, w, h, sw, sh))
        check((aw, ah) == (w, h),
              "desk %s: GTK allocation %dx%d is its size %dx%d" % (what, aw, ah, w, h))
        # A filled desk has labels, fields and an image; a blank one is the
        # page's background colour alone, or black where nothing is mapped.
        check(top < 950 and black < 900,
              "desk %s: drawn on screen (top colour %d, black %d per mille)"
              % (what, top, black))

    display_ = None

    def windowed(display):
        """The windowed layout: the Organizer is its own window, without the
        tab host that sizes its page again after a restore."""
        nonlocal display_
        display_ = display
        time.sleep(15)
        if not must("select " + b):
            return
        time.sleep(2)
        onScreen("in its own window")
        wid = mainWindow(display)
        check(bool(wid), "found the Organizer's window (%s)" % wid)
        if not wid:
            return
        wm = WindowManager(display)
        try:
            wm.iconify(int(wid, 16))
            time.sleep(1)
            must("select " + a)
            deskNode(a, "own window")
            wm.restore(int(wid, 16))
            time.sleep(2)
            onScreen("in its own window, after a new desk while minimized")
        finally:
            wm.close()

    def drive(display):
        nonlocal display_
        display_ = display
        time.sleep(15)
        if not must("select " + b):
            return
        time.sleep(2)
        onScreen("before minimizing")
        wid = mainWindow(display)
        host["wid"] = wid
        check(bool(wid), "found the main window (%s)" % wid)
        if not wid:
            return
        got = ask("mainwindow")
        xid = re.search(r"xid=(0x[0-9a-f]+)", got or "")
        check(xid is not None and int(xid.group(1), 16) == int(wid, 16),
              "the window to unmap is the main window: " + (got or "")[:200])
        wm = WindowManager(display)
        try:
            # 1: a new desk is built while the window is off screen.
            wm.iconify(int(wid, 16))
            until("mainwindow", lambda r: " iconized=1 " in r, "unmapped, the window is iconized")
            must("select " + a)
            deskNode(a, "new desk")
            minimized("after the new desk")
            wm.restore(int(wid, 16))
            until("mainwindow", lambda r: " iconized=0 " in r, "mapped again, it is not")
            time.sleep(2)
            onScreen("after a new desk while minimized")
            # 2: the selected calculation's state changes while off screen
            # (a job monitor's notice), the desk refreshes in place.
            wm.iconify(int(wid, 16))
            until("mainwindow", lambda r: " iconized=1 " in r, "iconized again (2)")
            # Failed: a real change from the stored (imported) state, and
            # one that starts no job monitoring.
            was = ask("state " + a)
            ask("counts")
            must("setstate " + a + " failed")
            until("counts", lambda r: re.search(r"applied=[1-9]", r) is not None,
                  "the state notice was applied while minimized")
            now = ask("state " + a)
            check(now == "Failed" and was != now, "the state changed: %s -> %s" % (was, now))
            minimized("after the state change")
            wm.restore(int(wid, 16))
            until("mainwindow", lambda r: " iconized=0 " in r, "mapped again (2)")
            time.sleep(2)
            onScreen("after a refresh while minimized")
            # 3: the project is selected and a new calculation appears in it
            # while off screen, as ecce-launch makes one: the folder reloads.
            must("select " + proj)
            time.sleep(2)
            n0 = ask("autoreloads")
            wm.iconify(int(wid, 16))
            until("mainwindow", lambda r: " iconized=1 " in r, "iconized again (3)")
            shutil.copytree(LIF, os.path.join(project, "LiF-2"), symlinks=True)
            until("autoreloads", lambda r: r.isdigit() and n0 is not None and n0.isdigit()
                  and int(r) > int(n0), "the project reloaded while minimized")
            deskNode(proj, "project reload")
            minimized("after the reload")
            wm.restore(int(wid, 16))
            until("mainwindow", lambda r: " iconized=0 " in r, "mapped again (3)")
            time.sleep(2)
            onScreen("after the project reloaded while minimized")
            # 4: restored and enlarged at once, as a maximize from the dock.
            wm.iconify(int(wid, 16))
            until("mainwindow", lambda r: " iconized=1 " in r, "iconized again (4)")
            must("select " + b)
            deskNode(b, "before an enlarging restore")
            minimized("before the enlarging restore")
            wm.restore(int(wid, 16), (1200, 900))
            until("mainwindow", lambda r: " iconized=0 " in r, "mapped again (4)")
            time.sleep(2)
            onScreen("after a restore that enlarged the window")
        finally:
            wm.close()

    for layout, steps in (("normal", drive), ("wide", windowed)):
      print("layout %s" % layout, flush=True)
      display_ = None
      open(cmds, "w").write("")
      setLayout(layout)
      with xdisplay.Display() as display:
          subprocess.run([os.path.join(apps.INSTALL, "bin", "ecce-gateway-start")],
                         env=display.env(), timeout=180)
          try:
              result = apps.run(display, "organizer", windowTimeout=60, settle=10,
                                env={"ECCE_TEST_ORGANIZER": cmds}, inspect=steps)
          finally:
              # ECCE_NO_REAP would keep ecce-gateway-stop from stopping the broker.
              env = dict(display.env())
              env.pop("ECCE_NO_REAP", None)
              subprocess.run([os.path.join(apps.INSTALL, "bin", "ecce-gateway-stop")],
                             env=env, timeout=120)
      log = result.log or ""
      died = re.search(r"Segmentation fault|SIGSEGV|SIGABRT|Aborted|"
                       r"terminate called", log)
      check(not result.crashed and not died
            and result.returncode not in (-6, -11),
            "the Organizer did not crash (returncode %s)" % result.returncode,
            log[-2000:])
      check(display_ is not None, "the commands ran")
    shutil.rmtree(work, ignore_errors=True)
    print("FAILED: " + ", ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
