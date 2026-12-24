#!/usr/bin/env python3
"""The monitor sets the state in a run folder that is a marked copy, whatever
encoding the system has: a UTF-8 .ecce-meta naming a folder with a letter
outside the locale's own code page must not end it."""
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
MONITOR = os.path.join(os.path.dirname(os.path.dirname(HERE)), "scripts", "eccejobmonitor")
STATE = "http://www.emsl.pnl.gov/ecce:state"
COPY = ".\thttp://www.emsl.pnl.gov/ecce:copyOf\t\tfile:///home/Łukasz Å/calc\n"
CODE = """
import importlib.machinery, importlib.util, sys
l = importlib.machinery.SourceFileLoader('mon', sys.argv[1])
m = importlib.util.module_from_spec(importlib.util.spec_from_loader('mon', l))
l.exec_module(m)
try:
    open('.ecce-meta').read()
    print('locale reads UTF-8')
except UnicodeDecodeError:
    pass
m.CopyMetaState(m.MSG_VAL_STAT_RUNNING)
m.CopyMetaState(0)
"""
with tempfile.TemporaryDirectory() as d:
    meta = os.path.join(d, ".ecce-meta")
    with open(meta, "wb") as f:
        f.write((COPY + ".\t%s\t\tSubmitted\n" % STATE).encode("utf-8"))
    # An ASCII locale stands in for Windows' code page.
    env = dict(os.environ, LC_ALL="C", PYTHONUTF8="0", PYTHONCOERCECLOCALE="0",
               PYTHONDONTWRITEBYTECODE="1")
    r = subprocess.run([sys.executable, "-c", CODE, MONITOR], cwd=d, env=env,
                       capture_output=True, text=True)
    got = open(meta, "rb").read()
    want = (COPY + ".\t%s\t\tComplete\n" % STATE).encode("utf-8")
    ok = r.returncode == 0 and got == want and sorted(os.listdir(d)) == [".ecce-meta"]
    if "locale reads UTF-8" in r.stdout:
        print("SKIP: this system's C locale reads UTF-8")
        sys.exit(77)
    print("%s  the state is set beside a non-ASCII folder name" % ("PASS" if ok else "FAIL"))
    if not ok:
        print(r.stderr[-800:], got)
    sys.exit(not ok)
