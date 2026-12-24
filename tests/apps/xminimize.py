#!/usr/bin/env python3
"""Minimize and restore a window on Xvfb, which has no window manager.

GTK takes an unmap it did not ask for as iconified, so wx sees the same
events as on a desktop.  From a shell, for a program's test script:

    xminimize.py minimize|restore|size TITLE      (display: $DISPLAY)

The window is the largest one whose title starts with TITLE.
"""

import ctypes
import ctypes.util
import os
import re
import subprocess
import sys


class WindowManager:
    """Minimize and restore as a window manager does: unmap and map the
    client's top-level window from another X connection."""

    def __init__(self, display):
        """display: its name, or an xdisplay.Display."""
        self.x = ctypes.CDLL(ctypes.util.find_library("X11") or "libX11.so.6")
        self.x.XOpenDisplay.restype = ctypes.c_void_p
        self.x.XOpenDisplay.argtypes = [ctypes.c_char_p]
        for f in (self.x.XUnmapWindow, self.x.XMapWindow):
            f.argtypes = [ctypes.c_void_p, ctypes.c_ulong]
        self.x.XResizeWindow.argtypes = [ctypes.c_void_p, ctypes.c_ulong,
                                         ctypes.c_uint, ctypes.c_uint]
        self.x.XFlush.argtypes = [ctypes.c_void_p]
        self.x.XCloseDisplay.argtypes = [ctypes.c_void_p]
        self.dpy = self.x.XOpenDisplay(getattr(display, "name", display).encode())
        if not self.dpy:
            raise RuntimeError("cannot open %s" % getattr(display, "name", display))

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


def find(title):
    """(id, width, height) of the largest window whose title starts so."""
    tree = subprocess.run(["xwininfo", "-root", "-tree"], stdout=subprocess.PIPE,
                          timeout=20).stdout.decode("utf-8", "replace")
    found = [(int(m.group(1), 16), int(m.group(3)), int(m.group(4)))
             for m in re.finditer(r'(?m)^ +(0x[0-9a-f]+) "([^"]*)".*?(\d+)x(\d+)\+', tree)
             if m.group(2).startswith(title)]
    return max(found, key=lambda f: f[1] * f[2]) if found else None


def main():
    what, title = sys.argv[1:3]
    window = find(title)
    if not window:
        print("xminimize: no window '%s'" % title)
        return 1
    if what == "size":
        print("xminimize: size %dx%d" % window[1:], flush=True)
        return 0
    wm = WindowManager(os.environ["DISPLAY"])
    if what == "minimize":
        wm.iconify(window[0])
    else:
        wm.restore(window[0])
    wm.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
