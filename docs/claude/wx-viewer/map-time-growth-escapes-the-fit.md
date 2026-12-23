---
type: pitfall
title: "A window grows when GTK maps it, after `fitToDisplay()` has clamped it; the `wxEVT_SIZE` re-fit that catches this is a race"
area: wx-viewer
paths: ["src/wxgui/ewxClasses/ewxWindowUtils.C", "src/wxgui/ewxClasses/ewxFrame.C", "tests/windowplace/window_place_test.C", "tests/apps/smallscreen_test.py"]
issues: [189, 1324]
---
`ewxFrame::Show()` fits and `keepOnDisplay()`s the window *before*
`wxFrame::Show()` maps it. GTK then gives the toplevel its own natural
height from the size hints the sizer set, so a window centred at its
pre-map size can end up taller, and below the display, after the clamp has
already run. What normally puts it back is the `wxEVT_SIZE` watcher in
`ewxWindowUtils.C`, and that is a race: it only fires while the window
reports itself shown, and gives up after three tries or when the size
matches the one a window manager refused.

Seen in the Calculation Editor at 1366x768: 570x613 at +400+120, one pixel
of the title-bar reserve below the screen, failing `apps_smallscreen_*`.
The same binary passed on Xvfb, where the watcher won the race.

`ewxFrame::Show()` therefore calls `keepOnDisplayOnceMapped()` before a
hidden frame is shown (#1324); apps need no clamp of their own.

- It waits for GTK's `map-event`, not for a `CallAfter()` from `Show()`: with
  a window manager wx may map the window only after the frame extents have
  arrived, and the deferred call would then run before the growth.
- It moves the window only if the *client* size grew. The outer size grows by
  the title bar at every map, and a window restored at the bottom edge would
  creep up each time it is opened.
- `ewxDialog` does not have it: a dialog still depends on the watcher.
- To test without the watcher, call `fitToScreen()` first (it binds the
  watcher), then `Bind(wxEVT_SIZE, ...)` a handler that does not `Skip()`:
  the last one bound runs first (`tests/windowplace/window_place_test.C`,
  ctest `window-place`).
