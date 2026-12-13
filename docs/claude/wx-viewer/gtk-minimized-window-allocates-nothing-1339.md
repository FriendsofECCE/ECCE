---
type: pitfall
title: "GTK3: a minimized window allocates nothing; Xvfb cannot minimize (no window manager)"
area: wx-viewer
paths: ["src/wxgui/jms/ToolTabs.C", "src/apps/organizer/CalcMgr.C", "tests/apps/desk_restore_test.py"]
issues: [1339, 1237]
---
While the main window is unmapped (minimized), GDK freezes its frame clock:
GTK runs no layout, so a panel built meanwhile (the Organizer's desk after a
tree update) keeps GTK's unallocated 1x1. Only `allocateNeverSized` (an idle
pass) or the layout after the window is mapped again allocates it, and the
idle pass needs some later event to run. So the desk's #1237 CallAfter now
allocates the splitter's children itself, and the host re-sizes the page on
view on restore and maximize (`wxEVT_ICONIZE`/`wxEVT_MAXIMIZE` in `setHost`).

Headless: Xvfb has no window manager, so `Iconize(true)` only sends a request
nobody answers (IsIconized stays false). `desk_restore_test.py` unmaps and maps
the window from a second X client (ctypes libX11), as a window manager does;
GDK takes an unmap it did not request as iconified, so wx sees the same
iconize events. Check `mainwindow` says `iconized=1` before trusting a run.
On raman this path left the desk drawn even before the fix; the one blank
desk seen (GTK 1x1, wx 603x556) came on a mapped window, 1 run in 7.
