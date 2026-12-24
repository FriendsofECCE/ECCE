#!/usr/bin/env python3
"""Every context menu is opened with ewxPopupMenu (or ewxPopupMenuChoice).

A plain PopupMenu lets a message delete the panel whose handler opened the menu
(docs/claude/wx-viewer/events-run-while-a-menu-is-open.md)."""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
ALLOWED = {
    "src/wxgui/ewxClasses/ewxWindowUtils.C": "the wrapper itself",
    "src/wxgui/wxthings/ThingMenubtn.C": "third-party widget, used by no program",
    "src/apps/gateway/Gateway.C": "its window list is filled by messages while it is open",
}
CALL = re.compile(r"(?<![A-Za-z0-9_])(PopupMenu|GetPopupMenuSelectionFromUser)\s*\(")
found = []
for folder, _, names in os.walk(os.path.join(ROOT, "src")):
    for name in names:
        path = os.path.join(folder, name)
        rel = os.path.relpath(path, ROOT)
        if not name.endswith((".C", ".cpp", ".H")) or rel in ALLOWED:
            continue
        with open(path, encoding="utf-8", errors="replace") as f:
            text = re.sub(r"/\*.*?\*/", lambda m: "\n" * m.group().count("\n"), f.read(), flags=re.S)
        for n, line in enumerate(text.split("\n"), 1):
            if CALL.search(line.split("//")[0]):
                found.append("%s:%d: %s" % (rel, n, line.strip()))
print("\n".join(found) if found else "ok: no plain PopupMenu")
sys.exit(1 if found else 0)
