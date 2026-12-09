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
"""

import ctypes
import ctypes.util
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


class WindowManager:
    """Minimize and restore as a window manager does: unmap and map the
    client's top-level window from another X connection."""

    def __init__(self, display):
        self.x = ctypes.CDLL(ctypes.util.find_library("X11") or "libX11.so.6")
        self.x.XOpenDisplay.restype = ctypes.c_void_p
        self.x.XOpenDisplay.argtypes = [ctypes.c_char_p]
        for f in (self.x.XUnmapWindow, self.x.XMapWindow):
            f.argtypes = [ctypes.c_void_p, ctypes.c_ulong]
        self.x.XResizeWindow.argtypes = [ctypes.c_void_p, ctypes.c_ulong,
                                         ctypes.c_uint, ctypes.c_uint]
        self.x.XFlush.argtypes = [ctypes.c_void_p]
        self.x.XCloseDisplay.argtypes = [ctypes.c_void_p]
        self.dpy = self.x.XOpenDisplay(display.name.encode())
        if not self.dpy:
            raise RuntimeError("cannot open %s" % display.name)

    def iconify(self, wid):
        self.x.XUnmapWindow(self.dpy, wid)
        self.x.XFlush(self.dpy)

    def restore(self, wid, size=None):
        self.x.XMapWindow(self.dpy, wid)
        if size:
            self.x.XResizeWindow(self.dpy, wid, size[0], size[1])
        self.x.XFlush(self.dpy)

    def close(self):
        self.x.XCloseDisplay(self.dpy)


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

    def send(line, wait):
        with open(cmds, "a") as f:
            f.write(line + "\n")
        time.sleep(wait)

    def drive(display):
        time.sleep(15)
        send("select " + b, 4)
        send("desk", 2)
        wid = mainWindow(display)
        host["wid"] = wid
        if not wid:
            return
        wm = WindowManager(display)
        try:
            # 1: a new desk is built while the window is off screen.
            wm.iconify(int(wid, 16))
            time.sleep(2)
            send("mainwindow", 2)
            send("select " + a, 5)
            wm.restore(int(wid, 16))
            time.sleep(4)
            send("mainwindow", 2)
            send("desk", 2)
            # 2: the selected calculation's state changes while off screen
            # (a job monitor's notice), the desk refreshes in place.
            wm.iconify(int(wid, 16))
            time.sleep(2)
            send("setstate " + a + " completed", 5)
            wm.restore(int(wid, 16))
            time.sleep(4)
            send("desk", 2)
            # 3: the project is selected and a new calculation appears in it
            # while off screen, as ecce-launch makes one: the folder reloads.
            send("select " + proj, 5)
            send("autoreloads", 1)
            wm.iconify(int(wid, 16))
            time.sleep(2)
            shutil.copytree(LIF, os.path.join(project, "LiF-2"), symlinks=True)
            time.sleep(8)
            send("autoreloads", 1)
            send("desk", 2)
            wm.restore(int(wid, 16))
            time.sleep(4)
            send("desk", 2)
            # 4: restored and enlarged at once, as a maximize from the dock.
            wm.iconify(int(wid, 16))
            time.sleep(2)
            send("select " + b, 5)
            wm.restore(int(wid, 16), (1200, 900))
            time.sleep(4)
            send("desk", 2)
        finally:
            wm.close()

    with xdisplay.Display() as display:
        subprocess.run([os.path.join(apps.INSTALL, "bin", "ecce-gateway-start")],
                       env=display.env(), timeout=180)
        try:
            result = apps.run(display, "organizer", windowTimeout=60, settle=10,
                              env={"ECCE_TEST_ORGANIZER": cmds}, inspect=drive)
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
    check(bool(host.get("wid")), "found the main window (%s)" % host.get("wid"))
    for l in log.splitlines():
        if "ECCE_TEST_ORGANIZER: " in l or "ORGANIZER: desk panel" in l:
            print("  | " + l[:500])
    mains = [l.split("ECCE_TEST_ORGANIZER: mainwindow: ", 1)[1] for l in log.splitlines()
             if "ECCE_TEST_ORGANIZER: mainwindow: " in l]
    desks = [l.split("ECCE_TEST_ORGANIZER: desk: ", 1)[1] for l in log.splitlines()
             if "ECCE_TEST_ORGANIZER: desk: " in l]
    check(len(mains) == 2, "two mainwindow replies (%d)" % len(mains), log[-3000:])
    if mains and host.get("wid"):
        xid = re.search(r"xid=(0x[0-9a-f]+)", mains[0])
        check(xid is not None and int(xid.group(1), 16) == int(host["wid"], 16),
              "the window unmapped is the main window (%s)" % mains[0][:200])
        check(" iconized=1 " in mains[0], "unmapped, the main window is iconized: "
              + mains[0][:200])
    if len(mains) == 2:
        check(" iconized=0 " in mains[1], "mapped again, it is not: " + mains[1][:200])
    reloads = [l.split("ECCE_TEST_ORGANIZER: autoreloads: ", 1)[1].strip()
               for l in log.splitlines() if "ECCE_TEST_ORGANIZER: autoreloads: " in l]
    check(len(reloads) == 2 and reloads[1].isdigit() and reloads[0].isdigit()
          and int(reloads[1]) > int(reloads[0]),
          "the project reloaded while minimized (%s)" % reloads)
    whats = ("before minimizing", "after a new desk while minimized",
             "after a refresh while minimized", None,
             "after the project reloaded while minimized",
             "after a restore that enlarged the window")
    check(len(desks) == len(whats), "%d desk replies (%d)" % (len(whats), len(desks)),
          log[-3000:])
    for i, d in enumerate(desks):
        what = whats[i] if i < len(whats) else "extra"
        if what is None:
            continue   # asked while minimized, for the log
        m = re.match(r"desk (\d+)x(\d+) shown=(\d) splitter=(\d+)x(\d+) .*"
                     r"alloc=(\d+)x(\d+) px=b(\d+)/d(\d+)", d)
        if not m:
            check(False, "desk reply %d parses: %s" % (i, d[:200]))
            continue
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
    shutil.rmtree(work, ignore_errors=True)
    print("FAILED: " + ", ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
