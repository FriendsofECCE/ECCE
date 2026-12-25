#!/usr/bin/env python3
"""The end of an output that is written, or seen, after the scheduler called
the job ended is still read.

A stand-in for sacct says COMPLETING while the last lines and the job's status
are not there yet, as on a login node that sees the run folder with a delay.
Every property must arrive, before the status, with both monitors.
"""

import os
import shutil
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import eccejobmonitor_sim as sim  # noqa: E402
from monitor_follow_test import messages  # noqa: E402

SCRIPTS = os.path.join(os.path.dirname(os.path.dirname(HERE)), "scripts")
PARSERS = os.path.join(SCRIPTS, "parsers")
FIX = os.path.join(HERE, "fixtures")
MONITORS = [("python", [sys.executable, os.path.join(SCRIPTS, "eccejobmonitor")])]
if shutil.which("perl"):
    MONITORS.append(("perl", ["perl", os.path.join(SCRIPTS, "eccejobmonitor.pl")]))

TEXT = os.path.join(FIX, "orca", "h2o_optfreq.out")


fails = 0


def check(ok, what):
    global fails
    print("  %s  %s" % ("ok  " if ok else "FAIL", what))
    fails += not ok


def blocks(msgs):
    """(bookmark, parse type, count, text) of every property message"""
    return [tuple(m[1:4]) + ("\0".join(m[4:]),) for m in msgs if m[0] == "jmPROP"]


def run(command, work, state, late, status="0", remove=False):
    """All messages; `late`: seconds between the state and the output's end;
    `remove`: the job removes its output at the very end."""
    os.makedirs(os.path.join(work, "bin"))
    now = os.path.join(work, "state")
    with open(now, "w") as fh:
        fh.write("RUNNING\n")
    sacct = os.path.join(work, "bin", "sacct")
    with open(sacct, "w") as fh:
        fh.write("#!/bin/sh\ncase \"$*\" in *'-o State'*) cat '%s';; esac\n" % now)
    os.chmod(sacct, 0o755)
    shutil.copy(os.path.join(PARSERS, "orca.desc"), os.path.join(work, "t.desc"))
    text = open(TEXT, "rb").read()
    cut = text.index(b"\n", text.rindex(b"VIBRATIONAL FREQUENCIES")) + 1
    job_out = open(os.path.join(work, "job.out"), "wb", buffering=0)
    job_out.write(text[:cut])
    out = os.path.join(work, "messages")
    env = dict(os.environ, PATH=os.path.join(work, "bin") + os.pathsep + os.environ["PATH"])
    with open(os.path.join(work, "log"), "w") as log:
        mon = subprocess.Popen(
            command + ["-commType", "stdio", "-monitoringMode", "live", "-jobOutputFile",
                       "job.out", "-parseDescriptorFile", "t.desc", "-parseTypes", "ALL",
                       "-outputFile", out, "-calcName", "p", "-logFile", "m.log",
                       "-filesToTransfer", "", "-importDir", work + os.sep,
                       "-timePauseReadLine", "1", "-timePauseJobExist", "1",
                       "-timePauseFileExist", "1", "-timePauseFileExistStat", "1",
                       "-timeLimitFileExistStat", "20", "-jobQ", "slurm", "-jobId", "77"],
            cwd=work, env=env, stdin=subprocess.DEVNULL, stdout=log, stderr=log)
        try:
            end = time.time() + 60 * 2
            while time.time() < end and not (os.path.exists(out) and blocks(messages(out))):
                time.sleep(0.2)
            time.sleep(2)
            with open(now + ".new", "w") as fh:
                fh.write(state + "\n")
            os.rename(now + ".new", now)
            time.sleep(late)
            job_out.write(text[cut:])
            job_out.close()
            if remove:
                time.sleep(1)
                os.remove(os.path.join(work, "job.out"))
                time.sleep(2)
            if status:
                with open(os.path.join(work, ".ecce.status"), "w") as fh:
                    fh.write(status + "\n")
            check(mon.wait(timeout=120 * 2) == 0,
                  "monitor exit status %s" % mon.returncode)
        finally:
            if mon.poll() is None:
                mon.kill()
                mon.wait()
    return messages(out)


def main():
    top = tempfile.mkdtemp(prefix="late-end-", dir=os.environ.get("ECCE_TEST_TMP"))
    try:
        for lang, command in MONITORS:
            whole = None
            # The last: a job the scheduler stopped, its status never written.
            for state, late, status, remove in (
                    ("COMPLETED", 0, "0", False), ("COMPLETING", 5, "0", False),
                    ("TIMEOUT", 2, "", False), ("COMPLETED", 3, "0", True)):
                print("%s monitor, %s, the end %d s later%s" %
                      (lang, state, late, ", then removed" if remove else ""))
                msgs = run(command, os.path.join(top, lang + state + str(late)),
                           state, late, status, remove)
                got = sorted(b[1:3] for b in blocks(msgs))
                whole = whole or got
                check(got == whole, "%d of %d blocks arrive%s" % (
                    len(got), len(whole), "" if got == whole else
                    "; missing: %s" % " ".join(sorted({b[0] for b in whole if b not in got}))))
                kinds = [m[0] for m in msgs]
                last = max(i for i, k in enumerate(kinds) if k == "jmPROP")
                check(any(k == "jmSTATUS" for k in kinds[last:]), "the status comes after them")
    finally:
        shutil.rmtree(top, ignore_errors=True)
    print("FAILED: %d" % fails if fails else "PASSED")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
