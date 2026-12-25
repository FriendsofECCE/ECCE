#!/usr/bin/env python3
"""A file fetched from a machine is written as bytes, and so is the copy of an extra input before it is sent.  Windows writes an open() without
O_BINARY as text, which turns each LF of a trajectory into CR LF, and no size check minds more bytes."""
import os
import re
import sys

TOP = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
bad = found = 0
for name in ("SshTransport.C", "OpenSshTransport.C"):
    text = open(os.path.join(TOP, "src/comm/rcommand", name), encoding="utf-8").read()
    for m in re.finditer(r"\bint out = open\(([^;]*);", text):
        found += 1
        if "O_BINARY" not in m.group(1):
            bad += 1
            print("FAIL %s:%d writes a fetched file as text" % (name, text.count("\n", 0, m.start()) + 1))
if found < 3:
    bad += 1
    print("FAIL only %d places found that write a fetched file" % found)
text = open(os.path.join(TOP, "src/comm/commxt/Launch.C"), encoding="utf-8").read()
staged = re.findall(r"ofs\.open\(([^;]*);", text)
if len(staged) < 4 or [s for s in staged if "binary" not in s]:
    bad += 1
    print("FAIL Launch.C stages an extra input file as text: %s" % staged)
print("FAILED" if bad else "PASSED, %d places" % found)
sys.exit(1 if bad else 0)
