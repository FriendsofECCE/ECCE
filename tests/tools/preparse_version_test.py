#!/usr/bin/env python3
"""#1323: preparse.py must store only calculations made by this tree's build.

The calculations it stores carry the version of the ECCE that imported them
(createdWith).  An install of another version (/opt/ecce when ECCE_TEST_HOME
is unset) stamped a 9.6.1 tree's examples 9.6.0 and parsed them with that
version's parsers.  So preparse.py refuses an install of another version
before anything is written, and refuses to store a calculation stamped with
another version.
"""
import importlib.util
import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
TOOL = os.path.join(ROOT, "tools", "examples", "preparse.py")

spec = importlib.util.spec_from_file_location("preparse", TOOL)
preparse = importlib.util.module_from_spec(spec)
spec.loader.exec_module(preparse)

failures = []


def check(ok, what):
    print("  %s %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        failures.append(what)


tree = open(os.path.join(ROOT, "data", "client", "config", "Version")).read().strip()
with tempfile.TemporaryDirectory() as tmp:
    #  An install of another version: refused, exit 1, nothing written.
    cfg = os.path.join(tmp, "install", "data", "client", "config")
    os.makedirs(cfg)
    with open(os.path.join(cfg, "Version"), "w") as f:
        f.write("0.0.1\n")
    env = dict(os.environ, ECCE_TEST_HOME=os.path.join(tmp, "install"),
               ECCE_TEST_WRAPPERS=os.path.join(tmp, "bin"))
    env.pop("ECCE_TEST_ANY_VERSION", None)
    examples = os.path.join(ROOT, "data", "client", "examples", "getting-started")
    before = sorted(os.path.join(d, f) for d, _, fs in os.walk(examples) for f in fs)
    run = subprocess.run([sys.executable, TOOL, "getting-started"], cwd=ROOT,
                         env=env, capture_output=True, text=True)
    check(run.returncode == 1, "an install of another version exits 1 (got %d)"
          % run.returncode)
    check("0.0.1" in run.stderr and tree in run.stderr,
          "and names both versions (%r)" % run.stderr.strip()[-200:])
    after = sorted(os.path.join(d, f) for d, _, fs in os.walk(examples) for f in fs)
    check(before == after, "nothing of the set is touched")

    #  A calculation stamped with another version is reported.
    calc = os.path.join(tmp, "calc")
    os.makedirs(calc)
    meta = os.path.join(calc, ".ecce-meta")
    with open(meta, "w") as f:
        f.write(".\thttp://www.emsl.pnl.gov/ecce:createdWith\t\t9.6.0\n")
    check(preparse.wrongVersion(calc) == "9.6.0",
          "a calculation created with 9.6.0 is caught")
    with open(meta, "w") as f:
        f.write(".\thttp://www.emsl.pnl.gov/ecce:createdWith\t\t%s\n" % tree)
    check(preparse.wrongVersion(calc) is None,
          "one created with this tree's %s passes" % tree)

print("PASS" if not failures else "FAILED: " + ", ".join(failures))
sys.exit(1 if failures else 0)
