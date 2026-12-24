#!/usr/bin/env python3
"""tests/patience.py, programs.py and summary.py: a hang still ends, a busy machine
gets time, a broken program is named, a failed test stays failed."""

import io
import os
import subprocess
import sys
import tempfile
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import patience  # noqa: E402
import programs  # noqa: E402
import summary  # noqa: E402

bad = 0


def check(ok, what):
    global bad
    bad += not ok
    print("%s  %s" % ("ok  " if ok else "FAIL", what))


def expires(code, seconds, **kw):
    start = time.monotonic()
    try:
        subprocess.run([sys.executable, "-c", code], timeout=seconds, **kw)
        return None
    except subprocess.TimeoutExpired:
        return time.monotonic() - start


patience.SHORTEST = 1
patience.install()
patience.install()
sleep = "import time; time.sleep(%s)"

patience.factor = lambda: 1.0
took = expires(sleep % 30, 1)
check(took is not None and took < 8, "idle machine: a hang ends at its limit")
patience.factor = lambda: 3.0
took = expires(sleep % 30, 1)
check(took is not None and 2.9 < took < 12, "busy machine: a hang ends at the stretched limit")
patience.factor = lambda: 20.0
check(expires(sleep % 2, 1) is None, "busy machine: a slow program is waited for")
r = subprocess.run([sys.executable, "-c", "import sys, time; t = sys.stdin.read();"
                    "print(t); sys.stdout.flush(); time.sleep(2); print('end')"],
                   input="in\n" * 50000, stdout=subprocess.PIPE, universal_newlines=True, timeout=1)
check(r.stdout.count("in\n") == 50000 and r.stdout.endswith("end\n"),
      "input and output are whole after a stretched wait")
t0 = time.monotonic()
check(expires(sleep % 30, 0.3) is not None and time.monotonic() - t0 < 8, "short waits stay short")
del patience.factor
import importlib  # noqa: E402
importlib.reload(patience)
check(1 <= patience.factor() <= patience.MOST, "the factor is between 1 and its maximum")
os.environ["ECCE_TEST_PATIENCE"] = "4"
check(patience.factor() >= 4, "ECCE_TEST_PATIENCE sets the smallest factor")
check(patience.waitFor(lambda: "", 0.1) == "" and patience.waitFor(lambda: 7, 5) == 7,
      "waitFor gives the value it waited for")

with tempfile.TemporaryDirectory() as d:
    def fake(name, body):
        path = os.path.join(d, name)
        with open(path, "w") as f:
            f.write("#!/bin/sh\n" + body)
        os.chmod(path, 0o755)
        return path
    check(programs.g16Problem(fake("ok", "echo ' Normal termination of Gaussian 16'\n")) == "",
          "a program that finishes is used")
    check("SIGSEGV" in programs.g16Problem(fake("crash", "kill -SEGV $$\n")), "a crash is named")
    check("exit status 1" in programs.g16Problem(fake("err", "exit 1\n")), "a refusal is named")
    check(programs.g16Problem(os.path.join(d, "none")) == "no Gaussian 16", "a missing one is named")
    old = os.environ["PATH"]
    os.environ["PATH"] = d + os.pathsep + old
    for word, good in (("idle", True), ("alloc\necho down*", True), ("inval", False), ("idle*", False)):
        fake("sinfo", "echo '%s'\n" % word.replace("\necho ", "'\necho '"))
        check((programs.slurmProblem() == "") == good, "Slurm node %r" % word)
    os.environ["PATH"] = old

LOG = """\
1/4 Testing: a
1/4 Test: a
Output:
----------------------------------------------------------
ok
<end of output>
Test time =   0.10 sec
----------------------------------------------------------
Test Passed.
----------------------------------------------------------

2/4 Testing: b
2/4 Test: b
Output:
----------------------------------------------------------
SKIP: Slurm has no usable node (inval)
<end of output>
Test time =   0.10 sec
----------------------------------------------------------
Test Passed.
----------------------------------------------------------

3/4 Testing: c
3/4 Test: c
Output:
----------------------------------------------------------
FAIL  Test Passed. is only said
<end of output>
Test time =  70.00 sec
----------------------------------------------------------
Test Failed.
----------------------------------------------------------

4/4 Testing: d
4/4 Test: d
Output:
----------------------------------------------------------
<end of output>
Test time =   1.00 sec
----------------------------------------------------------
Test Failed.
----------------------------------------------------------
"""
out = io.StringIO()
summary.report(summary.fromLastTest(LOG), {"c": 100.0, "d": 1.0}, out)
text = out.getvalue()
check("4 tests, 1 passed" in text and "Failed: 2" in text and "stopped at its time limit" in text,
      "summary: failed and timed out")
check("Skipped, whole or in part: 1" in text and "Slurm has no usable node (inval)" in text, "summary: skip with its reason")
check("70 s of 100" in text, "summary: slow against its limit")
print("%d failed" % bad)
sys.exit(1 if bad else 0)
