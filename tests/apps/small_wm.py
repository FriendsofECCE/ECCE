#!/usr/bin/env python3
"""
A window manager just big enough for the tests' Xvfb displays: a title bar
with a close box, focus on the newest window, Alt+F4.  It asks a window to
close the way a desktop does (WM_DELETE_WINDOW to the client), which nothing
does on a bare Xvfb.

    small_wm.py            run on $DISPLAY until the display goes
    clickClose / clickLastButton / altF4   what the user does, sent as real X input
"""

import sys

from Xlib import X, XK, Xatom, display, error, protocol
from Xlib.ext import xtest

BAR = 22        # height of the title bar, and width of its close box


class SmallWm(object):

    def __init__(self):
        self.d = display.Display()
        self.d.set_error_handler(lambda *_: None)   # windows go at any time
        self.root = self.d.screen().root
        self.frames = {}       # client id -> frame
        self.order = []        # client ids, the one in front last
        a = self.d.intern_atom
        self.protocols, self.delete = a("WM_PROTOCOLS"), a("WM_DELETE_WINDOW")
        self.state, self.active = a("WM_STATE"), a("_NET_ACTIVE_WINDOW")
        failed = error.CatchError(error.BadAccess)
        self.root.change_attributes(
            event_mask=X.SubstructureRedirectMask | X.SubstructureNotifyMask,
            onerror=failed)
        self.d.sync()
        if failed.get_error():
            sys.exit("small_wm: another window manager runs here")
        check = self.root.create_window(-9, -9, 1, 1, 0, X.CopyFromParent)
        for w in (self.root, check):
            w.change_property(a("_NET_SUPPORTING_WM_CHECK"), Xatom.WINDOW, 32,
                              [check.id])
        check.change_property(a("_NET_WM_NAME"), a("UTF8_STRING"), 8,
                              b"small_wm")
        self.root.change_property(a("_NET_SUPPORTED"), Xatom.ATOM, 32,
                                  [self.active])
        key = self.d.keysym_to_keycode(XK.XK_F4)
        self.root.grab_key(key, X.Mod1Mask, True, X.GrabModeAsync,
                           X.GrabModeAsync)
        self.d.sync()

    def manage(self, w):
        g = w.get_geometry()
        wide = self.root.get_geometry().width    # the close box stays on it
        f = self.root.create_window(
            max(min(g.x, wide - g.width), 0), max(g.y, 0), g.width, g.height + BAR, 0,
            X.CopyFromParent, background_pixel=0x3050a0,
            event_mask=X.SubstructureRedirectMask | X.SubstructureNotifyMask |
            X.ButtonPressMask)
        self.frames[w.id] = f
        w.change_save_set(X.SetModeInsert)
        w.reparent(f, 0, BAR)
        w.change_property(self.state, self.state, 32, [1, 0])
        f.map()
        w.map()
        self.activate(w)

    def activate(self, w):
        if w.id in self.order:
            self.order.remove(w.id)
        self.order.append(w.id)
        self.frames[w.id].configure(stack_mode=X.Above)
        w.set_input_focus(X.RevertToParent, X.CurrentTime)
        self.root.change_property(self.active, Xatom.WINDOW, 32, [w.id])

    def forget(self, wid):
        frame = self.frames.pop(wid, None)
        if not frame:
            return
        self.order.remove(wid)
        frame.destroy()
        if self.order:
            self.activate(self.d.create_resource_object("window",
                                                        self.order[-1]))

    def close(self, wid, when):
        w = self.d.create_resource_object("window", wid)
        w.send_event(protocol.event.ClientMessage(
            window=w, client_type=self.protocols,
            data=(32, [self.delete, when, 0, 0, 0])))
        print("small_wm: close '%s'" % _title(self.d, w), flush=True)

    def handle(self, e):
        if e.type == X.MapRequest:
            if e.window.id in self.frames:
                self.frames[e.window.id].map()
                e.window.map()
                self.activate(e.window)
            else:
                self.manage(e.window)
        elif e.type == X.ConfigureRequest:
            frame = self.frames.get(e.window.id)
            asked = {n: getattr(e, n) for n, bit in
                     (("x", X.CWX), ("y", X.CWY), ("width", X.CWWidth),
                      ("height", X.CWHeight)) if e.value_mask & bit}
            if frame:
                outer = dict(asked)
                if "height" in outer:
                    outer["height"] += BAR
                if outer:
                    frame.configure(**outer)
                asked.update(x=0, y=BAR)
            if asked:
                e.window.configure(**asked)
        elif e.type == X.DestroyNotify:
            self.forget(e.window.id)
        elif e.type == X.UnmapNotify and e.event.id != self.root.id:
            # Hidden by its program: give it back, it may be mapped again.
            if e.window.id in self.frames:
                e.window.reparent(self.root, 0, 0)
                self.forget(e.window.id)
        elif e.type == X.ButtonPress:
            for wid, frame in self.frames.items():
                if frame.id == e.window.id:
                    if e.event_x >= frame.get_geometry().width - BAR:
                        self.close(wid, e.time)
                    break
        elif e.type == X.KeyPress and self.order:
            self.close(self.order[-1], e.time)
        elif e.type == X.ClientMessage and e.client_type == self.active:
            if e.window.id in self.frames:
                self.activate(e.window)

    def run(self):
        for w in self.root.query_tree().children:
            a = w.get_attributes()
            if a.map_state == X.IsViewable and not a.override_redirect:
                self.manage(w)
        print("small_wm: ready", flush=True)
        while True:
            e = self.d.next_event()
            try:
                self.handle(e)
            except (error.XError, AttributeError, KeyError, ValueError) as x:
                print("small_wm: %s" % type(x).__name__, flush=True)
            self.d.flush()


def _title(d, w):
    p = w.get_full_property(d.intern_atom("_NET_WM_NAME"), X.AnyPropertyType)
    return p.value.decode("utf-8", "replace") if p else w.get_wm_name() or ""


def _named(d, title):
    """The frame of the window called `title`, found through its client."""
    for frame in reversed(d.screen().root.query_tree().children):
        for w in frame.query_tree().children:
            try:
                if title in _title(d, w):
                    return frame
            except error.XError:
                pass
    return None


def _click(name, title, place):
    d = display.Display(name)
    frame = _named(d, title)
    if frame:
        g = frame.get_geometry()
        dx, dy = place(g.width, g.height)
        xtest.fake_input(d, X.MotionNotify, x=g.x + dx, y=g.y + dy)
        xtest.fake_input(d, X.ButtonPress, 1)
        xtest.fake_input(d, X.ButtonRelease, 1)
        d.sync()
    d.close()
    return bool(frame)


def clickClose(name, title):
    """Click the close box of the window called `title` on display `name`."""
    return _click(name, title, lambda w, h: (w - BAR // 2, BAR // 2))


def clickLastButton(name, title):
    """Click the button at the lower right of an ECCE question: its action."""
    return _click(name, title, lambda w, h: (w - 60, h - 34))


def press(name, *syms):
    """Press the keys `syms` together on display `name`."""
    d = display.Display(name)
    keys = [d.keysym_to_keycode(k) for k in syms]
    for k in keys:
        xtest.fake_input(d, X.KeyPress, k)
    for k in reversed(keys):
        xtest.fake_input(d, X.KeyRelease, k)
    d.sync()
    d.close()


def altF4(name):
    press(name, XK.XK_Alt_L, XK.XK_F4)


if __name__ == "__main__":
    try:
        SmallWm().run()
    except error.ConnectionClosedError:
        pass
