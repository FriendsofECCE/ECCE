#!/usr/bin/env python3
"""CP2K forces from the old 'ATOMIC FORCES in [a.u.]' block (#783).

The old-format fixture is built after CP2K 2023.1's printed format (no real
2023.1 output was available); the same numbers in the new block must give
the same EGRADVEC, so the units agree.

    tests/parsers/cp2k_old_forces_test.py
"""
import os
import subprocess
import sys

from eccejobmonitor_sim import read_desc, replay

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
FIX = os.path.join(HERE, "fixtures", "cp2k")


def egradvec(name):
    desc = read_desc(os.path.join(REPO, "scripts/parsers/cp2k.desc"))
    result = replay(desc, os.path.join(FIX, name))
    entry = [e for e in desc.live_entries() if e.script == "cp2k.egradvec"][0]
    blocks = result.delivered_for(entry)
    return blocks[-1].text if blocks else None


old, new = egradvec("old_forces_2023_1.cp2kout"), egradvec("new_forces_same.cp2kout")
if old is None or new is None:
    sys.exit("FAIL: a force block was not delivered to the parser")
def run(text):
    return subprocess.run([sys.executable, os.path.join(REPO, "scripts/parsers/cp2k.egradvec")],
                          input=text, capture_output=True, text=True).stdout
a, b = run(old), run(new)
if a != b or "EGRADVEC" not in a or "-0.0438201600" not in a:
    sys.exit("FAIL: old and new block differ:\n%s\n%s" % (a, b))
print("ok: old and new force blocks give the same EGRADVEC")
