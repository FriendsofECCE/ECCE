---
type: pitfall
title: "The Builder's first layout runs at the viewer panel's construction size: at wx's 20x20 default the X rotation spinner got 20x1 px (#995)"
area: wx-viewer
paths: [src/apps/builder/Builder.C, src/wxgui/ewxClasses/ewxApp.C, tests/apps/spin_width_test.py]
issues: [995]
---
`Builder::Create` calls `OnNewClick` -> `setContext`, which raises the
frame (`gtk_window_present`) before `restoreSettings` and AUI have laid the
panes out. Mapping the frame size-allocates its children at the sizes they
were created with; the viewer's centre panel (`createMainPanel`) then gets
its first `wxEVT_SIZE` and `Layout()` at that size. At wx's default 20x20
the rotation row's `wxWrapSizer` put the X spin control on a second line
at 20x1 px, and GTK3 printed `for_size smaller than min-size` three times
(the spin button's entry and both buttons). Once per Builder frame, so in
one `ecce` process it repeats with every Builder that opens. AUI resized
the panel right after, so nothing looked wrong.

The panel is now created at the frame's client size. Do not move or defer
the raise instead (`services/tabbed-tool-frame-is-mapped-by-raise.md`:
it broke `apps_builder_upgrade`), and clamping only the spinner's width
left the warning, because the squeeze was in height.

Finding which control: a temporary branch in the GLib writer of
`ewxApp.C` that, on this message, prints `backtrace_symbols_fd` and walks
`wxTopLevelWindows` for `GTK_IS_SPIN_BUTTON` widgets whose GTK allocation
is <= 1 px, with each parent's class, name and wx/GTK sizes. The wanted
control is the one whose wx size is itself tiny (`wx=0,19+20x1`); the
other listed spins are merely not allocated yet (wx size fine, GTK
`-1,-1+1x1`). raman has no gdb, so this works where `ECCE_TEST_GDB` does
not. `tests/apps/spin_width_test.py` counts the warning.
