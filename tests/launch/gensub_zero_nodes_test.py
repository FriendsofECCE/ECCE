#!/usr/bin/env python3
"""gensub with a node count of 0 names the node count (#1449).

A stored node count of 0 used to surface as "Illegal division by zero".
No code, no services: a temp tree.

    tests/launch/gensub_zero_nodes_test.py
"""

import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(REPO, "tests", "queues"))
import run_tests as q   # noqa: E402


def main():
    g = q.Gensub()
    try:
        p = dict(q.PROFILES["basic"], nodes=0)
        try:
            g.script("slurm", "mopac", p)
            print("FAIL: gensub accepted nodes 0")
            return 1
        except RuntimeError as e:
            msg = str(e)
        ok = "Node count is 0" in msg and "division" not in msg
        print("  %s message: %s" % ("ok  " if ok else "FAIL", msg[-120:].strip()))
        return 0 if ok else 1
    finally:
        g.close()


if __name__ == "__main__":
    sys.exit(main())
