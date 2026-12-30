#!/usr/bin/env python3
"""A machine whose queue registration is broken does not end the program (#1577).

    queue_manager_missing_test.py --build <build dir>

Each case starts `launchjob queues` fresh, because the first reading of the
queue files is the one that used to abort (EE_FATAL "<machine>|queueMgrName:
not found!").  The broken machine must answer with no scheduler and a problem
that names the machine and what is missing; a good machine in the same files
must still read normally.  SKIPs (77) without the driver.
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
QFILE = "Queues: batch\n\nbatch|runLimit: 60\nbatch|minProcessors: 1\n"


def run_case(exe, tmp, label, broken_entry, want):
    """broken_entry: the registry lines of machine "broken"; want: words the
    problem must contain."""
    root = os.path.join(tmp, label)
    home, user = os.path.join(root, "home"), os.path.join(root, "user")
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
    write(os.path.join(prefs, "MyMachines"),
          line("good", ["ORCA"], OPTS) + line("broken", ["ORCA"], OPTS))
    write(os.path.join(prefs, "Queues"),
          "Queues: good broken\n\ngood|queueMgrName: Slurm\n"
          "good|prefFile: good.Q\n" + broken_entry)
    write(os.path.join(prefs, "good.Q"), QFILE)
    env = dict(os.environ, ECCE_HOME=home, ECCE_REALUSERHOME=user,
               ECCE_REALUSER="eccetest")
    env.pop("DISPLAY", None)
    r = subprocess.run([exe, "queues"], env=env, text=True, input="broken\ngood\n",
                       stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=60)
    lines = r.stdout.splitlines()
    bad = []
    b = lines[0] if lines else ""
    g = lines[1] if len(lines) > 1 else ""
    ok = (b.startswith("broken ") and "scheduler=none" in b and "problem=" in b
          and all(w in b.split("problem=", 1)[1] for w in want))
    print("%s  %s, broken machine: %s" % ("ok  " if ok else "FAIL", label,
                                         b or "(ended rc=%d) %s" % (
                                             r.returncode, r.stderr.strip()[-200:])))
    if not ok:
        bad.append(label + " broken")
    ok = "scheduler=Slurm queues=batch," in g and "problem=" not in g
    print("%s  %s, good machine: %s" % ("ok  " if ok else "FAIL", label, g or "(ended)"))
    if not ok:
        bad.append(label + " good")
    return bad


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--build", required=True)
    exe = os.path.join(os.path.abspath(ap.parse_args().build), "launchjob")
    if not os.access(exe, os.X_OK):
        print("SKIP: no " + exe)
        return 77
    bad = []
    tmp = tempfile.mkdtemp(prefix="ecce-qmgr-")
    try:
        # The ticket's case: a queue file but no queue manager line.
        bad += run_case(exe, tmp, "no manager", "broken|prefFile: good.Q\n",
                        ["broken", "queue manager"])
        bad += run_case(exe, tmp, "unknown manager",
                        "broken|queueMgrName: Bogus\nbroken|prefFile: good.Q\n",
                        ["broken", "Bogus"])
        bad += run_case(exe, tmp, "no queue file",
                        "broken|queueMgrName: Slurm\nbroken|prefFile: gone.Q\n",
                        ["broken", "gone.Q"])
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print("FAILED: %d" % len(bad) if bad else "All passed")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
