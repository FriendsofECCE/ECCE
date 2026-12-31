#!/usr/bin/env python3
"""A job store killed by a signal counts as ended (status 0) and is not
started again; one that exits with an error is (#415).  This is what
system("nohup ... > log 2>&1") gave, since sh and nohup exec the store, so
the test passes before and after the store stopped going through sh.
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
check(n == 1, "a store killed by SIGTERM is not started again (ran %d times)" % n)
check("eccejobstore exited with status value 0" in log,
      "and counts as status 0: %s" % log[-400:])
n, log = run(master, scratch, "kill -KILL $$")
check(n == 1, "nor one killed by SIGKILL (ran %d times)" % n)
n, log = run(master, scratch, "exit 7")
check(n == 2, "a store that exits with 7 is started again (ran %d times)" % n)
check("eccejobstore exited with status value 7" in log,
      "and its status is 7: %s" % log[-400:])
shutil.rmtree(scratch, ignore_errors=True)
print("FAILED" if failures else "PASSED")
sys.exit(1 if failures else 0)
