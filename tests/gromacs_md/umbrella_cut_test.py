#!/usr/bin/env python3
"""The windows of a stored pull, cut as umbrella_test.py and windows_job_test.py
cut theirs: the same call and the same environment, in a second and without gmx.
"""
import os
import shutil
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import run_tests as rt  # noqa: E402
from no_gmx_chain_test import FIX, TOP  # noqa: E402
from run_tests import check  # noqa: E402
from umbrella_test import umbrella  # noqa: E402


def main():
    rt.verbose = True
    tmp = tempfile.mkdtemp(prefix="umbrella-cut-")
    try:
        for n in ("pullx.xvg", "pullf.xvg", "traj.xtc"):
            shutil.copy(os.path.join(FIX, "pull", n), tmp)
        with open(os.path.join(tmp, "ecce_pp.top"), "w") as h:
            h.write(TOP)
        ws = umbrella("extract", tmp, "--spacing", "0.05",
                      "--out", os.path.join(tmp, "windows")).get("windows", [])
        check(len(ws) > 3, "%d windows were cut from the pull" % len(ws))
        for w in ws:
            with open(w["file"]) as h:
                lines = h.read().splitlines()
            check(len(lines) == 3158 + 3, "%s holds the whole system" % os.path.basename(w["file"]))
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    return 1 if rt.failures else 0


if __name__ == "__main__":
    sys.exit(main())
