#!/usr/bin/env python3
"""How long the Organizer's window does not answer during everyday actions
(#628), measured with ECCE_STALL_LOG.

    tests/apps/organizer_stalls_test.py [N]

A project of N (300) calculations is opened, selected and expanded, a
calculation is opened in the editor, and a job on a machine that takes 5 s for
every remote command (the stand-in ssh of fakessh/) is checked, reconnected
and terminated. Every pause of the event loop over 0.3 s is printed with the
call it was in. The actions in CURED may not pause for longer than given there;
the others are only printed.

Same installed tree and isolation as run_tests.py (ECCE_TEST_HOME). Exit 77
(skip) without an install or Xvfb.
"""
import bisect
import os
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)

import apps       # noqa: E402
import checks     # noqa: E402
import isolate    # noqa: E402
import xdisplay   # noqa: E402

SKIP = 77
PROJECT_META = os.path.join(ROOT, "tools", "screenshots", "data",
                            "project.ecce-meta")
CALC = os.path.join(HERE, "fixtures", "calc-water-opt")
N = 300
DELAY = 5
LIMIT = 2.0
# Reconnect also deletes the old properties, up to 2 s on a hard disk: its
# limit only says that no remote command (DELAY) runs in the window's thread.
CURED = {"check job on machine": LIMIT, "terminate": LIMIT, "reconnect": DELAY - 1}
MACHINE, HOST = "slowbox", "slowbox.invalid"

check = checks.Checks(16, "organizer stalls")


def symbols(path):
    """[(address, name)] of the program's functions, sorted."""
    if not shutil.which("nm"):
        return []
    out = subprocess.run(["nm", "-C", "--defined-only", path], capture_output=True,
                         text=True, errors="replace").stdout
    return sorted((int(m.group(1), 16), m.group(2).split("(")[0])
                  for m in re.finditer(r"(?m)^([0-9a-f]+) [tTwWuV] (.*)$", out))


def named(table):
    """Names for the calls the log gives as organizer+0x1234."""
    known = symbols(os.path.join(apps.INSTALL, "bin", "organizer"))

    def name(m):
        at = bisect.bisect_right(known, (int(m.group(1), 16), "\x7f")) - 1
        return known[at][1] if at >= 0 else m.group(0)
    for row in table:
        row[2] = [re.sub(r"\borganizer\+(0x[0-9a-f]+)", name, w) for w in row[2]]


def register(prefs):
    """The machine as Machine Registration would write it."""
    os.makedirs(prefs, exist_ok=True)
    files = {
        "MyMachines": "%s\t%s\tGeneric\tslow test machine\tUnspecified\t1:4\tssh\t"
                      ":NWChem\tMN:RD:SD:Q:TL:MM:SS:AA\n" % (MACHINE, HOST),
        "Queues": "Queues: %s\n%s|queueMgrName:   Shell\n" % (MACHINE, MACHINE),
        "CONFIG." + MACHINE: "NWChem: /usr/bin/true\nperlPath: /usr/bin\n"}
    for name, text in files.items():
        with open(os.path.join(prefs, name), "w") as h:
            h.write(text)


def runningCalc(folder, rundir, pid):
    """A calculation that runs on the slow machine as process pid."""
    shutil.copytree(CALC, folder)
    meta = os.path.join(folder, ".ecce-meta")
    text = open(meta).read()
    values = {"state": "Running", "job_jobid": str(pid), "job_path": rundir,
              "launch_machine": MACHINE, "launch_rundir": os.path.dirname(rundir),
              "launch_user": "student", "completiondate": ""}
    for key, value in values.items():
        text = re.sub(r"(?m)^(\.\thttp://www\.emsl\.pnl\.gov/ecce:%s\t[^\t\n]*\t).*$" % key,
                      lambda m: m.group(1) + value, text)
    with open(meta, "w") as h:
        h.write(text)


class Organizer(object):
    def __init__(self, work):
        self.work, self.seen, self.logged = work, 0, 0
        self.table = []             # (action, seconds, where)
        self.answers = {}

    def path(self, name):
        return os.path.join(self.work, name)

    def command(self, line, timeout=180):
        with open(self.path("commands"), "a") as h:
            h.write(line + "\n")
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            if os.path.exists(self.path("answers")):
                # One answer a line, ended by LF only: a CR inside an answer
                # must not make two (newline="" keeps it; so does split).
                rows = open(self.path("answers"), newline="").read().split("\n")[:-1]
                if len(rows) > self.seen:
                    self.seen += 1
                    return rows[self.seen - 1].split(": ", 1)[-1]
            time.sleep(0.05)
        return "no answer"

    def collect(self, action):
        """The pauses logged since the last call belong to action."""
        text = open(self.path("stalls")).read() if os.path.exists(self.path("stalls")) else ""
        ended = False       # a "still" entry comes again when the pause ends
        for line in text[self.logged:].splitlines():
            m = re.match(r"\S+\t\S+\t\d+\t([\d.]+) s\t(gap|still)", line)
            if m:
                ended = m.group(2) == "gap"
            if m and ended:
                self.table.append([action, float(m.group(1)), []])
            elif line.startswith("\t") and ended:
                self.table[-1][2].append(line.strip().split("\t", 1)[-1])
        self.logged = len(text)

    def act(self, action, line, settle=2, timeout=180):
        self.answers[action] = self.command(line, timeout)
        time.sleep(settle)
        self.collect(action)

    def worst(self, action):
        return max([s for a, s, _ in self.table if a == action] or [0])


def run(display, data, work):
    project = os.path.join(data, "users", "local", "big")
    os.makedirs(project)
    shutil.copy(PROJECT_META, os.path.join(project, ".ecce-meta"))
    for i in range(N):
        shutil.copytree(CALC, os.path.join(project, "calc%03d" % i))
    rundir = os.path.join(work, "runs", "job")
    os.makedirs(rundir)
    shutil.copy(os.path.join(CALC, "Outputs", "nwch.nwout"), rundir)
    # The job is a process of this test: the stand-in runs the cancel here.
    job = subprocess.Popen(["sleep", "900"], start_new_session=True)
    runningCalc(os.path.join(project, "job"), rundir, job.pid)
    register(os.path.join(display.env()["ECCE_REALUSERHOME"], ".ECCE"))
    control = tempfile.mkdtemp(prefix="cm-")    # a socket path must be short
    for name, text in (("delay", str(DELAY)), ("commands", ""), ("ssh.log", "")):
        with open(os.path.join(work, name), "w") as h:
            h.write(text)
    org = Organizer(work)
    url = "file://" + project

    def inspect(_display):
        org.command("treechildren " + url)          # the start is over
        org.collect("start")
        org.act("open the project's table", "foldertable " + url)
        org.act("select a calculation", "select %s/calc007" % url)
        org.act("expand the project", "treechildren " + url)
        org.act("open the editor", "start CalculationEditor %s/calc007" % url, 6)
        org.act("check job on machine", "checkonmachine %s/job" % url)
        org.act("reconnect", "reconnectjob %s/job" % url)
        org.act("terminate", "terminatejob %s/job" % url)
        org.table.append(["end", 0, []])

    env = {"ECCE_TEST_ORGANIZER": org.path("commands"),
           "ECCE_TEST_ORGANIZER_ANSWERS": org.path("answers"),
           "ECCE_STALL_LOG": org.path("stalls"),
           "PATH": os.path.join(HERE, "fakessh") + os.pathsep + display.env()["PATH"],
           "FAKE_SSH_DELAY_FILE": org.path("delay"), "FAKE_SSH_LOG": org.path("ssh.log"),
           "ECCE_SSH_CONTROL_DIR": control, "ECCE_ASKPASS": "/bin/false",
           "ECCE_FEEDBACK_STDERR": "1"}
    try:
        result = apps.run(display, "organizer", windowTimeout=90, settle=1, env=env,
                          inspect=inspect)
        ended = job.poll() is not None
    finally:
        if job.poll() is None:
            os.killpg(job.pid, signal.SIGKILL)
        job.wait()
        shutil.rmtree(control, ignore_errors=True)
    log = result.log or ""
    named(org.table)
    if os.environ.get("ECCE_STALLS_REPORT"):
        with open(os.environ["ECCE_STALLS_REPORT"], "w") as h:
            h.write(open(org.path("stalls")).read() + "\n" + open(org.path("ssh.log")).read() +
                    "\n" + log)

    print("  pauses of the window over 0.3 s, project of %d calculations:" % N)
    for action, seconds, where in org.table:
        if seconds:
            print("  %6.2f s  %s" % (seconds, action))
            for w in where[:6]:
                print("            " + w[:300])

    check(not result.crashed and org.table and org.table[-1][0] == "end",
          "the Organizer ran to the end", log[-1500:])
    check(os.path.exists(org.path("stalls")) and org.worst("start") > 0.3,
          "the log has the start-up pause", str(org.table[:1]))
    check(any(re.search(r"[a-z]\w*::\w+", " ".join(w)) for _, _, w in org.table),
          "the log names the calls the window waited for", str(org.table[:2]))
    check("rows=%d" % (N + 1) in org.answers.get("open the project's table", ""),
          "the table lists every calculation", str(org.answers))
    check(org.answers.get("select a calculation") == "ok", "a calculation is selected",
          str(org.answers))
    check("job" in org.answers.get("expand the project", ""), "the project is expanded")
    check(org.answers.get("open the editor", "no answer") != "no answer", "the editor opens")
    asked = open(org.path("ssh.log")).read()
    check(asked.count("delay=%d" % DELAY) >= 6, "the slow machine was asked", asked[-800:])
    said = org.answers.get("check job on machine", "")
    check("process %d" % job.pid in said.lower(), "Check Job on Machine reports the process", said)
    said = org.answers.get("reconnect", "")
    check(said.startswith("reconnected"), "the job is reconnected", said)
    said = org.answers.get("terminate", "")
    check("has been issued" in said or "process not found" in said,
          "the cancel was sent", said)
    check(ended, "the job's process has ended")
    check(os.path.exists(os.path.join(rundir, ".ecce.status")) and
          open(os.path.join(rundir, ".ecce.status")).read().strip() == "302",
          "the job monitor is told of the cancel")
    for action, limit in CURED.items():
        check(action in org.answers and org.worst(action) <= limit,
              "%s: the window answers within %.0f s" % (action, limit),
              "%.2f s" % org.worst(action))


def main():
    global N
    if len(sys.argv) > 1:
        N = int(sys.argv[1])
    if not os.path.exists(os.path.join(apps.WRAPPERS, "ecce-organizer")):
        print("SKIP: no ecce-organizer under %s" % apps.WRAPPERS)
        return SKIP
    if not shutil.which("Xvfb"):
        print("SKIP: no Xvfb")
        return SKIP
    try:
        settings = isolate.apply(apps.INSTALL)
    except isolate.IsolationError as exc:
        print("refusing to run: %s" % exc)
        return 1
    print(isolate.describe(settings))
    os.environ["ECCE_NO_REAP"] = "1"
    os.environ["GTK_THEME"] = "Adwaita"
    work = tempfile.mkdtemp(prefix="orgstall-",
                            dir=os.environ.get("ECCE_REALUSERHOME"))
    data = os.path.join(work, "data")
    os.makedirs(os.path.join(data, "users", "local"))
    os.environ["ECCE_LOCAL_DATA"] = data
    with xdisplay.Display() as display:
        gateway = os.path.join(apps.INSTALL, "bin", "ecce-gateway-start")
        subprocess.run([gateway], env=display.env(), timeout=180)
        try:
            run(display, data, work)
        finally:
            stop = os.path.join(apps.INSTALL, "bin", "ecce-gateway-stop")
            subprocess.run([stop], env=display.env(), timeout=120)
    shutil.rmtree(work, ignore_errors=True)
    return check.report()


if __name__ == "__main__":
    sys.exit(main())
