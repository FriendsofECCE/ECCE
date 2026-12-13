#!/usr/bin/env python3
"""A refused pre-parsed example copy says which check refused it (#1392).

    tests/apps/examples_refusal_test.py

Imports the docking examples from a copy whose stored/ trees are refusable
(wrong stamp; then two stored calculations).  The copy arm must log
"example copy failed (<reason>), parsing" for every example, with the
reason naming the stamp pair or the folder looked in, and still import all
three.  Exit 77 (skip) without an install or Xvfb.
"""
import os
import re
import subprocess
import sys
import tempfile

import apps

HERE = os.path.dirname(os.path.abspath(__file__))
SKIP = 77
WANT = {"stamp": r"example copy failed \(stamp \S+ \S+ \d+ != 1 [0-9a-f]+ \d+ for \S+\), parsing",
        "calc": r"example copy failed \(no single stored/<calc> in \S+/stored\), parsing"}


def main():
    msg = apps.versionMismatch()
    if msg:
        print(msg)
        return SKIP
    os.makedirs(os.path.expanduser("~/.cache"), exist_ok=True)
    failures = []
    for kind, pattern in WANT.items():
        out = tempfile.mkdtemp(prefix="examples-refusal-",
                               dir=os.path.expanduser("~/.cache"))
        env = dict(os.environ, ECCE_TEST_EXAMPLES_FAULT=kind)
        env.pop("ECCE_NO_PREPARSED", None)
        proc = subprocess.run([sys.executable, os.path.join(HERE, "examples_arm.py"),
                               out, "docking", "Examples/Docking", "3"],
                              env=env, capture_output=True, text=True)
        if proc.returncode == SKIP:
            print(proc.stdout.strip())
            return SKIP
        lines = [l for l in proc.stdout.splitlines() if "example copy failed" in l]
        for l in lines:
            print("log   " + l)
        m = re.search(r"^ARM \S+ \S+ (\d+) (\d+)$", proc.stdout, re.M)
        if proc.returncode or not m or m.group(2) != "3" or m.group(1) != "0":
            failures.append("%s: arm exit %d, summary %s" % (kind, proc.returncode,
                            m.group(0) if m else proc.stdout[-800:]))
        elif len(lines) != 3 or not all(re.search(pattern, l) for l in lines):
            failures.append("%s: expected 3 refusal lines matching %s, got %r"
                            % (kind, pattern, lines))
        else:
            print("ok    %s: all three refusals logged, all three parsed" % kind)
    for f in failures:
        print("FAIL  " + f)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
