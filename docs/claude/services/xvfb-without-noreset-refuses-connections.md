---
type: pitfall
title: Xvfb without -noreset refuses a window that connects while the last one leaves
area: services
paths: [tests/apps/xdisplay.py, tests/dialogs/harness.py]
issues: []
---
An X server restarts when its last client disconnects. A program that connects at
that moment gets "Unable to initialize GTK+, is DISPLAY set properly?" or
"wxEntryStart failed", in a different test each time. With two streams of short
connections 74 of 1000 were refused, with `-noreset` none. Every place that starts
Xvfb in the tests passes it; a new one must too.
