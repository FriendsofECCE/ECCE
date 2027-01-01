#!/usr/bin/env python3
"""A job store killed by a signal is started again, with status 128 + the
signal, as one that exits with an error is (#415).  This is what
system("nohup ... > log 2>&1") gave: sh did not exec the store and reported
the signal as 128 + it, so the test passes before and after the store
stopped going through sh.
jobstore_signal_test.py ECCEJOBMASTER SCRATCH"""
import os
import shutil
import subprocess
import sys

failures = 0


def check(ok, what):
    global failures
    print(("ok   " if ok else "FAIL ") + what)
    if not ok:
        failures += 1
    return ok


def read(path):
    return open(path, errors="replace").read() if os.path.exists(path) else ""


def run(master, scratch, ending):
    """Runs eccejobmaster (two tries) with a store that ends with `ending`;
    returns (how many times the store ran, eccejobmaster.log)."""
    shutil.rmtree(scratch, ignore_errors=True)
    home = os.path.join(scratch, "ecce")       # nothing a shell would expand
    job = os.path.join(scratch, "job")
    os.makedirs(os.path.join(home, "bin"))
    os.makedirs(job)
    runs = os.path.join(scratch, "runs.txt")
    store = os.path.join(home, "bin", "eccejobstore")
    with open(store, "w") as f:
        f.write('#!/bin/sh\necho run >> "$ECCE_TEST_RUNS"\n' + ending + '\n')
    os.chmod(store, 0o755)
    conf = os.path.join(job, "eccejobstore.conf")
    open(conf, "w").close()
    env = dict(os.environ, ECCE_HOME=home, ECCE_TEST_RUNS=runs,
               ECCE_REALUSERHOME=os.path.join(scratch, "user"),
               ECCE_JOB_LOGMODE="yes")
    subprocess.run([master, "-pipe", os.devnull, "-remoteDir", "/r",
                    "-calcURL", "http://localhost/c", "-restartTries", "2",
                    "-configFile", conf], cwd=job, env=env, timeout=90,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return read(runs).count("run"), read(os.path.join(job, "eccejobmaster.log"))


master, scratch = sys.argv[1], sys.argv[2]
n, log = run(master, scratch, "kill -TERM $$")
check(n == 2, "a store killed by SIGTERM is started again (ran %d times)" % n)
check("eccejobstore exited with status value 143" in log,
      "and its status is 143: %s" % log[-400:])
n, log = run(master, scratch, "kill -KILL $$")
check(n == 2, "and one killed by SIGKILL (ran %d times)" % n)
check("eccejobstore exited with status value 137" in log,
      "with status 137: %s" % log[-400:])
n, log = run(master, scratch, "exit 7")
check(n == 2, "a store that exits with 7 is started again (ran %d times)" % n)
check("eccejobstore exited with status value 7" in log,
      "and its status is 7: %s" % log[-400:])
shutil.rmtree(scratch, ignore_errors=True)
print("FAILED" if failures else "PASSED")
sys.exit(1 if failures else 0)
