#!/usr/bin/env python3
"""<filesystem> only through util/Filesystem.H: Apple declares std::filesystem
unavailable for the macOS 10.13 package, and no other system says a word.
Code that only Windows compiles (#ifdef _WIN32) may use it."""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
bad, seen = [], 0
for top in ("src", "include", "tests"):
    for folder, _, files in os.walk(os.path.join(ROOT, top)):
        for name in files:
            path = os.path.relpath(os.path.join(folder, name), ROOT)
            if not name.endswith((".C", ".H", ".cpp", ".h", ".hpp")) or path == os.path.join("include", "util", "Filesystem.H"):
                continue
            seen += 1
            windows = []            # one entry per open #if: is it Windows only?
            for number, line in enumerate(open(os.path.join(ROOT, path), errors="replace"), 1):
                if re.match(r"\s*#\s*if", line):
                    windows.append(bool(re.match(r"\s*#\s*(ifdef\s+_WIN32|if\s+defined\s*\(?\s*_WIN32\s*\)?\s*$)", line)))
                elif re.match(r"\s*#\s*(else|elif)", line) and windows:
                    windows[-1] = False
                elif re.match(r"\s*#\s*endif", line) and windows:
                    windows.pop()
                elif re.search(r"#\s*include\s*<filesystem>|std::filesystem", line.split("//")[0]) and not any(windows):
                    bad.append("%s:%d: %s" % (path, number, line.strip()))
for b in bad:
    print("FAIL  use util/Filesystem.H and ecce::fs here:", b)
print("%d files read, %d places to change" % (seen, len(bad)))
sys.exit(1 if bad or seen < 500 else 0)
