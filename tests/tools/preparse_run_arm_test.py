#!/usr/bin/env python3
"""#1393: preparse.py must refuse a set whose stored copy is a launched run.

The Docking examples' stored/ is a copy of a real run (Inputs/vina.vinain,
Inputs/vina.vinafrag, Outputs/vina.vinaout and launch metadata); the generic
rmtree+copytree of a parse would delete those files and the tool would still
exit 0.  Check the guard against the shipped sets: Docking is recognised as a
run, every other set as a parse, and a run named on the command line is
refused before anything is written.
"""
import importlib.util
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
TOOL = os.path.join(ROOT, "tools", "examples", "preparse.py")
sys.path.insert(0, os.path.join(ROOT, "tests", "apps"))

spec = importlib.util.spec_from_file_location("preparse", TOOL)
preparse = importlib.util.module_from_spec(spec)
spec.loader.exec_module(preparse)

failures = []


def check(ok, what):
    print("  %s %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        failures.append(what)


sets = preparse.setsOnDisk()
check("docking" in sets, "the docking set is one of the sets on disk")
check(len(preparse.runArms("docking")) == len(preparse.examplesOf("docking")),
      "every docking example is seen as a launched run")
for setId in sets:
    if setId != "docking":
        check(not preparse.runArms(setId),
              "%s is seen as a parse, as it is" % setId)

#  Named on the command line: exit 1, and nothing of the set touched.
stored = os.path.join(preparse.EXAMPLES, "docking")
before = sorted(os.path.join(d, f) for d, _, fs in os.walk(stored) for f in fs)
run = subprocess.run([sys.executable, TOOL, "docking"], cwd=ROOT,
                     capture_output=True, text=True)
check(run.returncode == 1, "preparse.py docking exits 1 (got %d)" % run.returncode)
check("refusing set" in run.stderr, "and says it is refusing the set")
after = sorted(os.path.join(d, f) for d, _, fs in os.walk(stored) for f in fs)
check(before == after, "the stored run is left as it was")
#  A trailing slash from shell completion must not walk past the refusal.
run = subprocess.run([sys.executable, TOOL, "docking/"], cwd=ROOT,
                     capture_output=True, text=True)
check(run.returncode == 1, "a trailing slash is refused too")

#  #1462: a parse leaves an empty Inputs/ in the working tree (git keeps no
#  empty directory, so the shipped sets never show it); only one with launch
#  inputs in it marks a run.
import tempfile
with tempfile.TemporaryDirectory() as tmp:
    for name, files in (("parsed", []), ("run", ["vina.vinain"])):
        inputs = os.path.join(tmp, "s", name, "stored", "calc", "Inputs")
        os.makedirs(inputs)
        for f in files:
            open(os.path.join(inputs, f), "w").close()
    saved = preparse.EXAMPLES, preparse.examplesOf
    preparse.EXAMPLES = tmp
    preparse.examplesOf = lambda setId: ["parsed", "run"]
    try:
        got = preparse.runArms("s")
        check(got == ["run"],
              "an empty Inputs/ is a parse, a filled one a run (got %s)" % got)
    finally:
        preparse.EXAMPLES, preparse.examplesOf = saved

#  #1466: launch_nodes alone marks a run.  A real .ecce-meta line has four
#  fields with the third empty; the value is the fourth.
with tempfile.TemporaryDirectory() as tmp:
    for name, nodes in (("parsed", "0"), ("run", "1")):
        calc = os.path.join(tmp, "s", name, "stored", "calc")
        os.makedirs(calc)
        with open(os.path.join(calc, ".ecce-meta"), "w") as fh:
            fh.write(".\thttp://www.emsl.pnl.gov/ecce:launch_nodes\t\t%s\n"
                     % nodes)
    saved = preparse.EXAMPLES, preparse.examplesOf
    preparse.EXAMPLES = tmp
    preparse.examplesOf = lambda setId: ["parsed", "run"]
    try:
        got = preparse.runArms("s")
        check(got == ["run"],
              "launch_nodes 1 without Inputs/ is a run (got %s)" % got)
    finally:
        preparse.EXAMPLES, preparse.examplesOf = saved

print("PASS" if not failures else "FAILED: " + ", ".join(failures))
sys.exit(1 if failures else 0)
