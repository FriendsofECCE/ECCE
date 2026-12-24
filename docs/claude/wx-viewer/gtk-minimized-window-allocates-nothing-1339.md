---
type: pitfall
title: "wxGTK gives a minimized window a 0x0 client area: a layout done then blanks the window for good (Mutter keeps it mapped); use StableFrame"
area: wx-viewer
paths: ["include/wxgui/StableFrame.H", "include/wxgui/ewxFrame.H", "include/wxgui/ewxDialog.H", "src/wxgui/jms/ToolTabs.C", "src/apps/organizer/CalcMgr.C", "tests/apps/desk_restore_test.py", "tests/apps/xminimize.py", "tests/machregister/launcher_test.py"]
issues: [1339, 1453, 1237]
---
`wxTopLevelWindowGTK::DoGetClientSize` returns 0x0 while `IsIconized()`. Two
things follow when a program changes a window that is minimized:

- `Layout()` gives every control in it size 0. The Organizer rebuilds its desk
  after a tree update this way (#1339).
- `Fit()`/`SetSizeHints()` take window size minus client size (the whole
  window) for the border, so the window grows by its own size each time: the
  Launcher went from 605x550 to 1210x1029, with rows missing or on top of each
  other (#1453, a machine change while minimized).

On restore the window has the size it had, so no size event comes and nothing
lays it out again. `StableSize<Base>` (`StableFrame` for a wxFrame) keeps the
true client size; `ewxFrame` and `ewxDialog` derive from it. **A new top-level
window must be an ewxFrame, ewxDialog or StableFrame, not a bare wxFrame.**

Mutter (GNOME) does not unmap a minimized window: it stays `IsViewable`, only
`_NET_WM_STATE_HIDDEN` is set, and no map or size event comes on restore. The
3-D view skips its paints while minimized (`SoWxRenderArea::isVisible`), but a
change of colour or rotation made meanwhile was drawn after the restore there.

Headless: Xvfb has no window manager, so `Iconize(true)` is a request nobody
answers. `tests/apps/xminimize.py` unmaps and maps the window from a second X
client; GTK takes that as iconified. The 0x0 layout and the growth show
there, but not the final picture, since the window is mapped again and sized. For the
real thing use `ShellDisplay` of `xwayland_paint_test.py` (headless
gnome-shell) with `--unsafe-mode`, and minimize, restore and take the picture
through `org.gnome.Shell.Eval` and `org.gnome.Shell.Screenshot` (add
`Main.overview.hide()`; client messages from another X client did not restore
the window there).
