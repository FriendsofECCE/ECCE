#!/usr/bin/env python3
"""The real eccejobmonitor joins the small state files of a running job
(Join= beside File=, #1506), in its Python and its Perl form.

A made-up job (a sleep process, queue "shell") with twelve windows, each with
its state in wNN/ecce-window.  Checked, live:
  - the first block is the table as it is, in number order;
  - a changed state gives a new block while the job runs, an unchanged one none;
  - a monitor killed and started again sends the whole table at once;
  - when the job is over, the file sent at the end is the last state, although
    the job itself never wrote it (stopped by a time limit).

    tests/parsers/monitor_join_test.py
"""

import os
import shutil
import subprocess
import sys
import tempfile
import time

import monitor_follow_test as mf
from monitor_follow_test import check, messages

SCRIPTS = os.path.join(mf.ROOT, "scripts")

DESC = """[TABLE]
Script=x.table
File=ecce-windows.txt
Join=w[0-9]*/ecce-window
Begin=ecce-windows.txt
[END]

[PROGRESS]
Begin=^ECCE-WINDOWS done (\\d+)/(\\d+)
Progress=windows point=$1/$2
[END]
"""


def state(work, n, text):
    d = os.path.join(work, "w%02d" % n)
    os.makedirs(d, exist_ok=True)
    with open(os.path.join(d, "ecce-window.new"), "w", newline="\n") as h:
        h.write("ECCE-WINDOW %d 0.%d %s\n" % (n, 20 + n, text))
    os.replace(os.path.join(d, "ecce-window.new"), os.path.join(d, "ecce-window"))


def table(work):
    return "".join(open(os.path.join(work, "w%02d" % n, "ecce-window"), newline="").read()
                   for n in range(1, 101 + 1) if os.path.isdir(os.path.join(work, "w%02d" % n)))


def tables(path):
    return [m[4] for m in (messages(path) if os.path.exists(path) else [])
            if m[0] == "jmPROP" and len(m) > 4 and m[2] == "TABLE"]


def wait_for(what, seconds=40):
    until = time.time() + seconds
    while time.time() < until:
        if what():
            return True
        time.sleep(0.3)
    return False


def monitor(work, command, name, pid):
    log = open(os.path.join(work, name + ".log"), "wb")
    return subprocess.Popen(
        command + ["-commType", "stdio", "-monitoringMode", "live",
                   "-jobOutputFile", "job.out", "-parseDescriptorFile", "t.desc",
                   "-parseTypes", "ALL", "-outputFile", os.path.join(work, name), "-calcName", "p",
                   "-logFile", os.path.join(work, name + ".mlog"), "-filesToTransfer", "",
                   "-importDir", work + os.sep, "-timePauseReadLine", "1", "-timePauseJobExist", "1",
                   "-timePauseFileExist", "1", "-timePauseFileExistStat", "1",
                   "-jobQ", "shell", "-jobId", str(pid)],
        cwd=work, stdin=subprocess.DEVNULL, stdout=log, stderr=subprocess.STDOUT)


def one(command, label):
    print("== " + label)
    work = tempfile.mkdtemp(prefix="ecce-join-")
    try:
        with open(os.path.join(work, "t.desc"), "w", newline="\n") as h:
            h.write(DESC)
        with open(os.path.join(work, "job.out"), "w", newline="\n") as h:
            h.write("ECCE-WINDOWS done 0/12\n")
        for n in list(range(1, 12)) + [100]:
            state(work, n, "waiting - 0 0")
        job = subprocess.Popen(["sh", "-c", "echo $$; exec sleep 300"], stdout=subprocess.PIPE, text=True)
        pid = int(job.stdout.readline())
        first = os.path.join(work, "first")
        mon = monitor(work, command, "first", pid)
        check(wait_for(lambda: tables(first)), "the table arrives while the job runs")
        check(tables(first)[:1] == [table(work)], "it holds every window, in number order")
        time.sleep(5)
        check(len(tables(first)) == 1, "nothing is sent while nothing changes")
        state(work, 1, "running production 5 20")
        check(wait_for(lambda: tables(first)[-1:] == [table(work)]), "a changed state is sent")

        mon.kill()
        mon.wait()
        state(work, 1, "done production 20 20")
        state(work, 2, "running equilibration 1 2")
        second = os.path.join(work, "second")
        mon = monitor(work, command, "second", pid)
        check(wait_for(lambda: tables(second)), "a monitor started again sends the table")
        check(tables(second)[:1] == [table(work)], "with what happened while there was none")

        state(work, 2, "running production 7 20")
        job.terminate()
        job.wait()
        with open(os.path.join(work, ".ecce.status"), "w") as h:
            h.write("201\n")
        try:
            mon.wait(timeout=90)
        except subprocess.TimeoutExpired:
            mon.kill()
        check(mon.returncode == 0, "the monitor ended (%s)" % mon.returncode)
        msgs = messages(second)
        check("ecce-windows.txt" in [m[4] for m in msgs if m[0] == "jmFILE"], "the table is sent at the end")
        with open(os.path.join(work, "ecce-windows.txt"), newline="") as h:
            check(h.read() == table(work), "as the stopped job left it")
        check(any(m[0] == "jmSTATUS" and m[1].startswith("201") for m in msgs), "and the job's own status")
    finally:
        shutil.rmtree(work, ignore_errors=True)


def main():
    one([sys.executable, os.path.join(SCRIPTS, "eccejobmonitor")], "Python")
    perl = shutil.which("perl")
    if perl:
        one([perl, os.path.join(SCRIPTS, "eccejobmonitor.pl")], "Perl")
    else:
        print("no perl: the Perl monitor is not tested")
    print("ok" if not mf.failures else "%d failures" % len(mf.failures))
    return 1 if mf.failures else 0


if __name__ == "__main__":
    sys.exit(main())
