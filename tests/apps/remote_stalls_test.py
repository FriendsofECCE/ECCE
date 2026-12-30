#!/usr/bin/env python3
"""The longest time the window stands still while a machine answers slowly
(#628): every action that asks a machine over ssh, on a stand-in ssh that
waits before each command ("slow"), and with a real ssh to a local port that
never says a word ("silent"). ECCE_STALL_LOG measures the pauses.

remote_stalls_test.py [slow|silent] [ACTION...]     (no argument: slow, all)
ECCE_STALLS_REPORT=FILE keeps the measured pauses with their calls."""
import getpass
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps       # noqa: E402
import checks     # noqa: E402
import isolate    # noqa: E402
import login_wait_notices_test as waits  # noqa: E402
import organizer_stalls_test as stalls   # noqa: E402
import xdisplay   # noqa: E402

SKIP = 77
DELAY = 3           # s before each answer of the slow machine
SILENT = 8          # s until a login to the silent one is given up
MANY = 3            # jobs of Reconnect Selected
LIMIT = 2.0         # s; less than one answer (DELAY)
LAUNCH_LIMIT = 0.5  # s; a launch asks many times
RUNS = ("check", "files", "tail", "tail-close", "shell", "status", "reconnect",
        "reconnect-many", "clean", "launch", "launcher", "quit")
CURED = ("check", "files", "tail", "tail-close", "shell", "status", "clean",
         "launch", "launcher")
LAUNCHES = {"launch": "new", "launcher": "panel"}    # action: its calculation


class Remote(object):
    def __init__(self, kind, display, data, work):
        self.kind, self.work, self.display = kind, work, display
        self.panel = ""
        project = os.path.join(data, "users", "local", "far")
        os.makedirs(project)
        shutil.copy(stalls.PROJECT_META, os.path.join(project, ".ecce-meta"))
        self.url = "file://" + project
        self.runs = os.path.join(work, "runs")
        for name in ["job", "old", "new", "panel"] + ["many%d" % i for i in range(MANY)]:
            rundir = os.path.join(self.runs, name)
            os.makedirs(rundir)
            shutil.copy(os.path.join(stalls.CALC, "Outputs", "nwch.nwout"), rundir)
            stalls.runningCalc(os.path.join(project, name), rundir, 999999)
        # Clean needs a job that has ended, Launch one that has not run.
        self.state(os.path.join(project, "old"), "Complete")
        for name in LAUNCHES.values():
            self.state(os.path.join(project, name), "Ready")
        self.project = project
        stalls.register(os.path.join(display.env()["ECCE_REALUSERHOME"], ".ECCE"))
        # Without queue, time limit and account: Launch asks for none.  With a
        # user name, which the Launch panel wants before it logs in.
        machines = os.path.join(display.env()["ECCE_REALUSERHOME"], ".ECCE", "MyMachines")
        text = open(machines).read()
        with open(machines, "w") as h:
            h.write(text.replace(":Q:TL", "").replace(":AA", "").replace("\tMN:", "\tUN:MN:"))
        # What Set Up Remote Access stores: without it no status is asked.
        with open(os.path.join(os.path.dirname(machines), "MachPrefs"), "w") as h:
            h.write("%s:\t%s|ssh||%s|%s||1|1|0|0|0|0\n" % (
                stalls.MACHINE, getpass.getuser(), self.runs, self.runs))
        # The program notes each start: a job submitted twice shows here.
        program = os.path.join(work, "nwchem")
        with open(program, "w") as h:
            h.write("#!/bin/sh\nrank=${OMPI_COMM_WORLD_RANK:-${PMI_RANK:-0}}\n"
                    "[ $# -gt 0 ] && [ $rank = 0 ] && pwd >> %s/started\nexit 0\n" % work)
        os.chmod(program, 0o755)
        # The terminal of Shell in Run Directory notes its command and ends.
        self.terminal = os.path.join(work, "terminal")
        with open(self.terminal, "w") as h:
            h.write('#!/bin/sh\nprintf "%%s\\n" "$*" >> %s/terminal.log\n' % work)
        os.chmod(self.terminal, 0o755)
        config = os.path.join(os.path.dirname(machines), "CONFIG." + stalls.MACHINE)
        text = open(config).read()
        with open(config, "w") as h:
            h.write(text.replace("/usr/bin/true", program))
        self.control = tempfile.mkdtemp(prefix="cm-")   # a socket path must be short
        for name, text in (("delay", str(DELAY)), ("commands", ""), ("ssh.log", ""),
                           ("logins", "")):
            with open(os.path.join(work, name), "w") as h:
                h.write(text)
        self.listener, sshdir = waits.silentMachine(work)
        if kind == "slow":
            sshdir = os.path.join(HERE, "fakessh")
        self.org = stalls.Organizer(work)
        self.env = {
            "ECCE_TEST_ORGANIZER": self.org.path("commands"),
            "ECCE_TEST_ORGANIZER_ANSWERS": self.org.path("answers"),
            "ECCE_STALL_LOG": self.org.path("stalls"),
            "PATH": sshdir + os.pathsep + display.env()["PATH"],
            "FAKE_SSH_DELAY_FILE": self.org.path("delay"),
            "FAKE_SSH_LOG": self.org.path("ssh.log"),
            "ECCE_SSH_CONNECT_TIMEOUT": str(SILENT),
            "ECCE_SSH_CONTROL_DIR": self.control, "ECCE_ASKPASS": "/bin/false",
            "ECCE_FEEDBACK_STDERR": "1", "ECCE_TERMINAL": self.terminal}

    @staticmethod
    def state(folder, value):
        meta = os.path.join(folder, ".ecce-meta")
        text = open(meta).read()
        with open(meta, "w") as h:
            h.write(re.sub(r"(?m)^(\.\thttp://www\.emsl\.pnl\.gov/ecce:state\t[^\t\n]*\t).*$",
                           lambda m: m.group(1) + value, text))

    def stored(self, name, key):
        text = open(os.path.join(self.project, name, ".ecce-meta")).read()
        m = re.search(r"(?m)^\.\thttp://www\.emsl\.pnl\.gov/ecce:%s\t[^\t\n]*\t(.*)$" % key, text)
        return m.group(1) if m else ""

    def started(self):
        path = os.path.join(self.work, "started")
        return open(path).read().split() if os.path.exists(path) else []

    def asked(self):
        return len(open(os.path.join(self.work,
                        "ssh.log" if self.kind == "slow" else "logins")).readlines())

    def act(self, name):
        org, url = self.org, self.url
        if name == "files":
            p = subprocess.run([os.path.join(apps.WRAPPERS, "ecce-fetch"), "--list",
                                url + "/job", "*"], env=dict(self.display.env(), **self.env),
                               stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                               stderr=subprocess.STDOUT, text=True, timeout=180)
            org.answers[name] = p.stdout.strip()[-300:]
            time.sleep(1)
            org.collect(name)
            return
        if name == "launcher":      # the panel first; its own pauses are not the launch
            org.command("start CalculationEditor %s/panel" % url)
            end = time.monotonic() + 60
            while time.monotonic() < end and \
                    "launch=enabled" not in org.command("setup launch"):
                time.sleep(1)
            org.collect("open launcher")
            # Why the button stays off, should it: the check's detail says it.
            self.panel = " ".join("%s=%s" % (what, org.command("setup launch " + what).strip()[:60])
                                  for what in ("launchable", "state", "username", "rundir", "machine"))
        at = org.logged
        org.act(name, {
            "check": "checkonmachine %s/job" % url,
            "tail": "tail %s student %s/job/nwch.nwout" % (stalls.MACHINE, self.runs),
            "tail-close": "tail-close",
            "shell": "rmtask %s/job Shell in Calculation Run Directory..." % url,
            "status": "machinestatus %s" % stalls.MACHINE,
            "reconnect": "reconnectjob %s/job" % url,
            "reconnect-many": "reconnectselected " +
                              " ".join("%s/many%d" % (url, i) for i in range(MANY)),
            "clean": "cleanrundir %s/old" % url,
            "launch": "launchselected %s/new" % url,
            "launcher": "setup launch go",
            "quit": "close"}[name], 15 if name == "quit" else 2,
            # A launch answers when it has submitted: one slow answer per step.
            600 if name in LAUNCHES else 180)
        if name == "shell" and self.kind == "slow":   # the terminal starts after the wait
            log = os.path.join(self.work, "terminal.log")
            apps.patience.waitFor(lambda: os.path.exists(log), max(DELAY, SILENT) * 4)
            org.answers[name] += "; terminal: " + (open(log).read().strip()
                                                   if os.path.exists(log) else "none")
        if name == "status":    # its questions go on; the next action waits for them
            count, end = -1, time.monotonic() + 90
            while count != self.asked() and time.monotonic() < end:
                count = self.asked()
                time.sleep(max(DELAY, SILENT) + 2)
        if name == "quit":      # a pause that the program's end cut off
            log = org.path("stalls")   # written at the first pause only: none, no file
            still = re.findall(r"([\d.]+) s\tstill", open(log).read()[at:] if os.path.exists(log) else "")
            org.table.append([name, max([float(s) for s in still] or [0]), []])

    def close(self):
        self.listener.close()
        shutil.rmtree(self.control, ignore_errors=True)


def waited(org, action):
    """The calls of the action's longest pause, so that a failure names them."""
    rows = [r for r in org.table if r[0] == action]
    where = max(rows, key=lambda r: r[1])[2] if rows else []
    return "".join("\n        " + w[:300] for w in where[:12])


def run(kind, names, display, data, work, check):
    far = Remote(kind, display, data, work)
    org = far.org
    asked, launched = {}, {}

    def inspect(_display):
        org.command("treechildren " + far.url)
        org.collect("start")
        for name in names:
            before, jobs = far.asked(), len(far.started())
            far.act(name)
            asked[name] = far.asked() - before
            if name in LAUNCHES:
                time.sleep(DELAY)
                if kind == "slow":
                    # The job notes its start after the submit has answered;
                    # a late note would be counted for the next launch.
                    apps.patience.waitFor(lambda: far.stored(LAUNCHES[name], "job_jobid")
                                          not in ("", "999999") and
                                          len(far.started()) > jobs, 120)
                launched[name] = (len(far.started()) - jobs,
                                  far.stored(LAUNCHES[name], "job_jobid"),
                                  far.stored(LAUNCHES[name], "state"))
        org.table.append(["end", 0, []])

    try:
        result = apps.run(display, "organizer", windowTimeout=90, settle=1, env=far.env,
                          inspect=inspect)
    finally:
        far.close()
    stalls.named(org.table)
    if os.environ.get("ECCE_STALLS_REPORT"):
        with open(os.environ["ECCE_STALLS_REPORT"], "w") as h:
            for action, seconds, where in org.table:
                h.write("%6.2f s  %s\n%s" % (seconds, action, "".join(
                    "            %s\n" % w[:400] for w in where[:12])))
            h.write((result.log or "")[-6000:])
    print("  %-16s %8s %6s  answer" % ("action", "longest", "asked"))
    for name in names:
        print("  %-16s %6.2f s %6d  %s" % (name, org.worst(name), asked.get(name, 0),
                                          org.answers.get(name, "")[:110].replace("\n", " ")))
    check(not result.crashed and org.table and org.table[-1][0] == "end",
          "%s: the Organizer ran to the end" % kind, (result.log or "")[-1500:])
    for name in names:
        if name in CURED:
            # Without a question to the machine the figure would say nothing.
            limit = LAUNCH_LIMIT if name in LAUNCHES else LIMIT
            check((asked.get(name) or name == "tail-close") and org.worst(name) <= limit,
                  "%s, %s: the window answers within %.1f s" % (kind, name, limit),
                  "%.2f s, asked %d%s" % (org.worst(name), asked.get(name, 0), waited(org, name)))


        if name == "shell" and kind == "slow":
            said = org.answers.get(name, "")
            check(said.startswith("ok") and "ssh" in said and stalls.HOST in said,
                  "slow, shell: the terminal logs in to the machine", said[-300:])
        if name in LAUNCHES:
            jobs, jobid, state = launched.get(name, (-1, "", ""))
            if kind == "slow":
                check(jobs == 1 and jobid not in ("", "999999"),
                      "slow, %s: one job started, and ECCE knows its number" % name,
                      "started %d, number '%s', state %s%s" % (jobs, jobid, state,
                          ", panel: " + far.panel if name == "launcher" else ""))
            else:
                said = org.answers.get(name, "") if name == "launch" else \
                    "\n".join(re.findall(r"ECCE_TEST_LAUNCH: (.*)", result.log or ""))
                check(jobs == 0 and state == "Ready" and "did not answer" in said,
                      "silent, %s: no job, still Ready, and a message says why" % name,
                      "started %d, state %s: %s" % (jobs, state, said[-300:]))


def main():
    args = sys.argv[1:]
    kind = args.pop(0) if args and args[0] in ("slow", "silent") else "slow"
    names = args or list(RUNS)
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
    check = checks.Checks(1 + sum(n in CURED for n in names) + sum(n in LAUNCHES for n in names) +
                          (kind == "slow" and "shell" in names), "remote stalls " + kind)
    work = tempfile.mkdtemp(prefix="farstall-", dir=os.environ.get("ECCE_REALUSERHOME"))
    data = os.path.join(work, "data")
    os.makedirs(os.path.join(data, "users", "local"))
    os.environ["ECCE_LOCAL_DATA"] = data
    with xdisplay.Display() as display:
        gateway = os.path.join(apps.INSTALL, "bin", "ecce-gateway-start")
        subprocess.run([gateway], env=display.env(), timeout=180)
        try:
            run(kind, names, display, data, work, check)
        finally:
            stop = os.path.join(apps.INSTALL, "bin", "ecce-gateway-stop")
            subprocess.run([stop], env=display.env(), timeout=120)
    shutil.rmtree(work, ignore_errors=True)
    return check.report()


if __name__ == "__main__":
    sys.exit(main())
