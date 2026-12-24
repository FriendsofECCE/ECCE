#!/usr/bin/env python3
"""A running program sees a machine and its queues added to the files (#1492).

    queues_reload_test.py --build <build dir>

`launchjob queues` answers one machine name per line in one process; the files
change between the questions.  SKIPs (77) without the driver.
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from machines_test import REPO, line, write  # noqa: E402

OPTS = "MN:RD:SD:UN:Q:TL"


def qfile(*names):
    text = "Queues: %s\n\n" % " ".join(names)
    for n in names:
        text += "%s|runLimit: 60\n%s|minProcessors: 1\n%s|maxProcessors: 8\n" % (n, n, n)
    return text


def registry(*names):
    text = "Queues: %s\n\n" % " ".join(names)
    for n in names:
        text += "%s|queueMgrName: Slurm\n%s|prefFile: %s.Q\n" % (n, n, n)
    return text


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--build", required=True)
    exe = os.path.join(os.path.abspath(ap.parse_args().build), "launchjob")
    if not os.access(exe, os.X_OK):
        print("SKIP: no " + exe)
        return 77
    bad = []
    tmp = tempfile.mkdtemp(prefix="ecce-queues-")
    p = None
    try:
        home, user = os.path.join(tmp, "home"), os.path.join(tmp, "user")
        site, prefs = os.path.join(home, "siteconfig"), os.path.join(user, ".ECCE")
        os.makedirs(os.path.join(home, "data"))
        os.symlink(os.path.join(REPO, "data", "client"),
                   os.path.join(home, "data", "client"))
        os.makedirs(site)
        for f in ("DataServers", "QueueManagers"):
            shutil.copy(os.path.join(REPO, "siteconfig", f), site)
        write(os.path.join(site, "Machines"), line("localhost", ["ORCA"], "WS"))
        write(os.path.join(site, "Queues"),
              "Queues: localhost\n\nlocalhost|queueMgrName: Shell\n")
        write(os.path.join(prefs, "MyMachines"), line("one", ["ORCA"], OPTS))
        write(os.path.join(prefs, "Queues"), registry("one"))
        write(os.path.join(prefs, "one.Q"), qfile("small"))
        env = dict(os.environ, ECCE_HOME=home, ECCE_REALUSERHOME=user,
                   ECCE_REALUSER="eccetest")
        p = subprocess.Popen([exe, "queues"], env=env, text=True,
                             stdin=subprocess.PIPE, stdout=subprocess.PIPE)

        def ask(name, want, why):
            p.stdin.write(name + "\n")
            p.stdin.flush()
            got = p.stdout.readline().strip()
            ok = want in got
            print("%s  %s: %s" % ("ok  " if ok else "FAIL", why, got or "(ended)"))
            if not ok:
                bad.append(why)

        #  #1491: a login that failed is recorded with its reason.
        env.pop("DISPLAY", None)
        r = subprocess.run([exe, "login", "nohost.invalid", "tester"], env=env,
                           text=True, stdout=subprocess.PIPE, timeout=60)
        ok = "Last login failed (" in r.stdout
        print("%s  login: %s" % ("ok  " if ok else "FAIL", r.stdout.strip()))
        if not ok:
            bad.append("login")
        ask("one", "registered=1 scheduler=Slurm queues=small,", "as started")
        ask("two", "registered=0 scheduler=none", "not there yet")
        # The registry first: the machine is still unknown, nothing may stop.
        write(os.path.join(prefs, "two.Q"), qfile("batch"))
        write(os.path.join(prefs, "Queues"), registry("one", "two"))
        ask("two", "registered=0 scheduler=none", "queues before the machine")
        write(os.path.join(prefs, "MyMachines"),
              line("one", ["ORCA"], OPTS) + line("two", ["ORCA"], OPTS))
        ask("two", "registered=1 scheduler=Slurm queues=batch,", "machine added")
        write(os.path.join(prefs, "one.Q"), qfile("small", "long"))
        ask("one", "queues=long,small, kept=small",
            "queue added; an old pointer still reads")
        # Caught half-written: the last good reading stays.
        write(os.path.join(prefs, "MyMachines"),
              line("one", ["ORCA"], OPTS) + "two\ttwo\n")
        ask("two", "registered=1 scheduler=Slurm", "half a machine line")
        write(os.path.join(prefs, "MyMachines"),
              line("one", ["ORCA"], OPTS) + line("two", ["ORCA"], OPTS))
        write(os.path.join(prefs, "Queues"), registry("one") +
              "Queues: one two\ntwo|queueMgrName: Slurm\n")
        ask("one", "scheduler=Slurm", "half a queue entry")
    finally:
        if p:
            p.stdin.close()
            p.wait(timeout=20)
        shutil.rmtree(tmp, ignore_errors=True)
    print("FAILED: %d" % len(bad) if bad else "All passed")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
