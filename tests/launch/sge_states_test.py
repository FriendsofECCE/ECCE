#!/usr/bin/env python3
"""SGE job states the monitor must follow (Python and, when perl is there,
the Perl twin), with a stand-in qstat on the PATH:

  - a running job that is suspended (s, S, T) and rescheduled (Rr) is still
    alive: the monitor keeps following it until it leaves qstat;
  - a held job (hqw) is queued, not "neither queued nor running";
  - job 12 is not job 120: once 12 leaves qstat the monitor ends, even while
    job 120 keeps running.

    tests/launch/sge_states_test.py
"""

import os
import re
import shutil
import subprocess
import sys
import tempfile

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
jobQ SGE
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
timeLimitJobExist 3
timePauseReadLine 1
timePauseReadLinePartial 1
timeLimitFileExistStat 3
timePauseFileExistStat 1
"""

DESC = "[TE]\nBegin=HEAT\nLines=1\nFrequency=last\nScript=none\n[END]\n"

HEADER = ("job-ID  prior   name       user         state submit/start at     "
          "queue                          slots ja-task-ID\n"
          + "-" * 100 + "\n")


def line(job, state):
    return "%7s 0.55500 test       user         %-5s 01/01/2027 10:00:00 all.q@node1 1" % (
        job, state)


START = "echo start >> job.out"
HEAT = "echo 'HEAT OF FORMATION = 1' >> job.out"

# (what, job id, lines printed on every poll, [(state, shell action)] for
# polls 1..n; after poll n the job has left qstat and written its status)
CASES = [
    ("suspended and rescheduled while running", "12", [],
     [("Rr", START), ("s", ""), ("S", ""), ("T", ""), ("Rr", ""), ("r", HEAT)]),
    ("held before it starts", "12", [],
     [("hqw", ""), ("hqw", ""), ("hqw", ""), ("hqw", ""), ("hqw", ""),
      ("r", START + "; " + HEAT)]),
    ("job 12 beside job 120", "12", [line("120", "r")],
     [("r", START), ("r", HEAT)]),
]


def qstat_script(always, steps):
    out = ["#!/bin/sh",
           "n=$(cat count 2>/dev/null || echo 0)",
           "n=$((n + 1))",
           "echo $n > count",
           "printf '%s'" % HEADER.replace("\n", "\\n")]
    out += ["echo '%s'" % a for a in always]
    out.append("case $n in")
    for i, (state, action) in enumerate(steps, 1):
        out.append("  %d) echo '%s'; %s ;;" % (i, line("12", state), action or ":"))
    out.append("  *) echo 0 > .ecce.status ;;")
    out.append("esac")
    return "\n".join(out) + "\n"


def run(command, job, always, steps):
    work = tempfile.mkdtemp(prefix="ecce-sgestates-")
    try:
        bin_ = os.path.join(work, "bin")
        os.makedirs(bin_)
        path = os.path.join(bin_, "qstat")
        with open(path, "w") as f:
            f.write(qstat_script(always, steps))
        os.chmod(path, 0o755)
        for name, text in (("eccejobmonitor.conf", CONF), ("test.desc", DESC)):
            with open(os.path.join(work, name), "w") as f:
                f.write(text)
        env = dict(os.environ, PATH=bin_ + os.pathsep + os.environ["PATH"])
        try:
            mon = subprocess.run(
                command + ["-configFile", "eccejobmonitor.conf", "-jobId", job,
                           "-bookmark", "0"],
                cwd=work, env=env, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                stderr=subprocess.STDOUT, timeout=60)
            out, ended = mon.stdout, True
        except subprocess.TimeoutExpired as exc:
            out, ended = exc.stdout or b"", False
        try:
            polls = int(open(os.path.join(work, "count")).read().strip() or 0)
        except (OSError, ValueError):
            polls = 0
        statuses = re.findall(r"jmSTATUS\s*(\d+)",
                              out.replace(b"\x00", b" ").decode(errors="replace"))
        return statuses, polls, ended
    finally:
        shutil.rmtree(work, ignore_errors=True)


def main():
    failures = []
    for lang, command in MONITORS:
        for what, job, always, steps in CASES:
            statuses, polls, ended = run(command, job, always, steps)
            # It saw the job leave qstat (one poll past the steps) and ended
            # with the job's own status.
            ok = (ended and polls > len(steps) and "302" not in statuses
                  and statuses[-1:] == ["0"])
            print("%s %s: %s (statuses %s, %d polls, %s)" % (
                "ok   " if ok else "FAIL ", lang, what, statuses, polls,
                "ended" if ended else "still running after 60 s"))
            if not ok:
                failures.append("%s %s" % (lang, what))
    if failures:
        print("FAILED: " + "; ".join(failures))
        return 1
    print("PASSED")
    return 0


if __name__ == "__main__":
    sys.exit(main())
