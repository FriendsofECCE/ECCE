---
type: pitfall
title: "Over ssh every GTK program can wait 25 s at start for a desktop portal that cannot start: GUI tests run without a session bus (#1097)"
area: services
paths: ["tests/apps/xdisplay.py", "tests/dialogs/harness.py", "tests/apps/panelmetrics.py"]
issues: [1097]
---
A user who logs in only over ssh still has a session bus
(`/run/user/UID/bus`). wxWidgets asks its `org.freedesktop.portal.Desktop` for
settings; the bus starts `xdg-desktop-portal`, which needs a display, fails or
hangs, and the caller blocks for D-Bus' 25 s. The window is up by then, but
nothing in it runs.

- Signs: GUI tests just over a fixed wait, a `dialogs` run taking an hour
  instead of seven minutes, load near zero, the program in `do_sys_poll`.
  `journalctl --user | grep portal` shows the start attempts. It comes and goes
  with the state of the portal unit.
- `tests/apps/xdisplay.py` (on import) and `tests/dialogs/harness.py` set
  `DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent`. This also keeps tests away
  from the user's keyring. A test that needs a bus starts its own
  (`xwayland_paint_test.py`).
- With shorter starts another weakness showed: `apps.run()` missed a window whose X
  id had belonged to the program before it ("no window" after 60 s). It now waits
  for the old program to be gone.
- A user with X forwarding over ssh met the same wait until the wrappers set an
  empty `GTK_THEME` there: `portal-wait-is-wxwidgets-gtk-theme-372.md`.
