---
type: pitfall
title: "Builder Ctrl+S: two unpainted boxes stay on screen for the length of the save; the cause is still open, savewatch lists the windows (#1576)"
area: wx-viewer
paths: ["src/apps/builder/Builder.C", "src/wxgui/ewxClasses/ewxWindowUtils.C", "include/wxgui/ewxWindowUtils.H", "tests/apps/builder_save_flash_test.py"]
issues: [1576]
---
Seen on GNOME (Debian 13, one program, the Builder in its own window, 17
atoms): for about 0.9 s after Ctrl+S, a plain grey box of 313x103 px over the
3-D view and a 103x39 px box at the frame's client origin (0,0), holding the
status bar's last log line wrapped to two lines ("11:02:43 AM:" / "Warning:
Added"). Both appear at the start of `doSave()` and go when it returns.
During that time nothing else in the window is drawn again, so they are
windows of their own (popups or native children) mapped by the X server
before GTK could paint or move them, not something drawn into the frame.

Ruled out by reading the code: `doSave()` and `doSaveThumb()` open no
dialog, progress or busy window (only `wxBusyCursor`); the data layer
(`src/tdat`, `src/dsm`) has no wx call and no yield; the offscreen
thumbnail uses a surfaceless EGL context with an FBO, no window;
`ToolLog`'s box is a decorated dialog. The log line is the text the
status bar's tooltip holds (`ewxLogTextCtrl` sets it with every warning),
wrapped at a width too small for it, which fits a GTK tooltip window
mapped with an older tooltip's size; unconfirmed.

`savewatch <name>` (scene script) marks the structure edited, sends
`ID_ACCEL_SAVE` as Ctrl+S does and, at the stages busy / stored / thumb of
`doSave()` (`p_saveProbe`), writes each window on screen that was not there
before: `toplevel <GTK type> "<title>" x,y wxh` for mapped GTK top-level
windows (tooltips and menus included), `native x,y wxh` for native child
windows, `wx <class> x,y wxh` for shown wx windows (`ewxShownWindows`).
Test: `apps_builder_save_flash` (classic and detail layouts); a "new" line
fails it and names the window. Xvfb has no compositor, so a pass there does
not show the flash is gone on GNOME.
