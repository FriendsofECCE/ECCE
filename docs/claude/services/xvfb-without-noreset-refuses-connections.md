---
type: pitfall
title: Xvfb without -noreset refuses a window that connects while the last one leaves
area: services
paths: [tests/apps/xdisplay.py, tests/dialogs/harness.py, tests/dialogs/display_reset_test.py]
issues: [474]
---
An X server restarts when its last client disconnects. A program that connects at
that moment gets "Unable to initialize GTK+, is DISPLAY set properly?" or
"wxEntryStart failed", in a different test each time. With two streams of short
connections 74 of 1000 were refused, with `-noreset` none. Every place that starts
Xvfb in the tests passes it; a new one must too.
One program after another is enough: no two need to run at the same time.
`xvfb-run` does not pass it either: give `-s "-screen 0 1280x1024x24 -noreset"`
(`-s` replaces its default screen). `tests/dialogs/display_reset_test.py` checks
the source tree for both; with `--loop` it counts refused connections.
