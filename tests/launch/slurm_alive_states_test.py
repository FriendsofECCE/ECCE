#!/usr/bin/env python3
"""A Slurm job that is alive but neither PENDING nor RUNNING (nodes still
booting: CONFIGURING; suspended by preemption or scontrol: SUSPENDED) is not a
finished job.  The real monitors (Python and, when perl is there, the Perl
twin), with stand-in sacct and squeue on the PATH, must keep waiting through
three polls in such a state and send the running status once the job runs.

    tests/launch/slurm_alive_states_test.py
"""

import os
import re
import shutil
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
SCRIPTS = os.path.join(REPO, "scripts")
MONITORS = [("python", [sys.executable, os.path.join(SCRIPTS, "eccejobmonitor")])]
if shutil.which("perl"):
    MONITORS.append(("perl", ["perl", os.path.join(SCRIPTS, "eccejobmonitor.pl")]))

CONF = """host localhost
calcName test
ecceVersion test
monitoringMode live
jobQ Slurm
commType stdio
jobOutputFile job.out
jobOutputFile2 job.out
parseTypes ALL
mdTask no
mdPrepareTask no
mdBatchOutput no
mdPMFOutput no
logMode yes
parseDescriptorFile test.desc
timePauseJobExist 1
"""

DESC = "[TE]\nBegin=HEAT\nLines=1\nFrequency=last\nScript=none\n[END]\n"

# Polls 1-3 in the state given by sacct (and squeue -o %T), then running.
SACCT = """#!/bin/sh
n=$(cat count 2>/dev/null || echo 0)
n=$((n + 1))
echo $n > count
if [ $n -le 3 ]; then echo "%(sacct)s"; else echo RUNNING; echo "HEAT OF FORMATION = 1" > job.out; fi
"""
SQUEUE = """#!/bin/sh
case "$*" in
  *%%T*) echo "%(squeue)s" ;;
  *) echo "None|N/A" ;;
esac
"""

CASES = [
    ("CONFIGURING from sacct", "CONFIGURING", "CONFIGURING"),
    # Accounting off: sacct prints its error, the state comes from squeue.
    ("SUSPENDED from squeue", "sacct: error: Slurm accounting storage is disabled", "SUSPENDED"),
]


def run(command, sacct, squeue):
    work = tempfile.mkdtemp(prefix="ecce-slurmalive-")
    try:
        bin_ = os.path.join(work, "bin")
        os.makedirs(bin_)
        subst = {"sacct": sacct, "squeue": squeue}
        for name, body in (("sacct", SACCT % subst), ("squeue", SQUEUE % subst)):
            path = os.path.join(bin_, name)
            with open(path, "w") as f:
                f.write(body)
            os.chmod(path, 0o755)
        for name, text in (("eccejobmonitor.conf", CONF), ("test.desc", DESC)):
            with open(os.path.join(work, name), "w") as f:
                f.write(text)
        env = dict(os.environ, PATH=bin_ + os.pathsep + os.environ["PATH"])
        mon = subprocess.Popen(
            command + ["-configFile", "eccejobmonitor.conf", "-jobId", "48236722",
                       "-bookmark", "0"],
            cwd=work, env=env, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT)
        text = b""
        deadline = time.time() + 60
        os.set_blocking(mon.stdout.fileno(), False)
        while time.time() < deadline and b"jmSTATUS" not in text:
            time.sleep(0.5)
            try:
                chunk = mon.stdout.read()
            except BlockingIOError:
                chunk = None
            if chunk:
                text += chunk
            if mon.poll() is not None:
                break
        mon.kill()
        mon.wait()
        try:
            polls = int(open(os.path.join(work, "count")).read().strip() or 0)
        except (OSError, ValueError):
            polls = 0
        return text.replace(b"\x00", b" ").decode(errors="replace"), polls
    finally:
        shutil.rmtree(work, ignore_errors=True)


def main():
    failures = []
    for lang, command in MONITORS:
        for what, sacct, squeue in CASES:
            text, polls = run(command, sacct, squeue)
            first = re.search(r"jmSTATUS (\d+)", text)
            ok = first is not None and first.group(1) == "301" and polls >= 4
            print("%s %s: %s (first status %s after %d polls)" % (
                "ok   " if ok else "FAIL ", lang, what,
                first.group(1) if first else "none", polls))
            if not ok:
                failures.append("%s %s" % (lang, what))
    if failures:
        print("FAILED: " + "; ".join(failures))
        return 1
    print("PASSED")
    return 0


if __name__ == "__main__":
    sys.exit(main())
