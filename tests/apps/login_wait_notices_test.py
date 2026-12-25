#!/usr/bin/env python3
"""Notices that arrive while the Organizer waits for a machine that never
answers (#780).

    tests/apps/login_wait_notices_test.py [fetch|remote|quit|queued|button|
                                       batch|tail|clean ...]
    tests/apps/login_wait_notices_test.py --central [others|...]

fetch   ecce-fetch from a slow machine (the stand-in ssh of fakessh/: after a
        failed login the calculation is not used again); another program
        removes the calculation in the wait
remote  ecce-remote put to a machine that never answers; the same removal
quit    ecce-fetch from a machine that never answers; the session ends in the
        wait. Not with ecce-remote: it uses nothing of the window afterwards.
queued  the removal comes just before ecce-remote's wait and is still queued
        when that begins
button  the same before a click on Check Job on Machine in the progress box:
        the box may not be deleted inside its own click
batch   Launch Selected runs while Check Job on Machine waits; its batch ends
        first, and that may not let the removal through to the check
tail    the window goes while Tail waits for its login; the notices are held
clean   back then, so a hook ends the window. The same for Clean Run Directory

With --central the session is a client of a central server on this machine
(ecce-remote-setup), and the notices go through that server's TCP broker, with
the data server logins. Without names: fetch, queued and

others  another user of the server sends the same notice in the wait, under
        their own name and under the first user's: neither may reach the first

The machine that never answers is a local port that accepts and stays silent.
Freed memory is overwritten (MALLOC_PERTURB_), so that its use shows.

Same installed tree and isolation as run_tests.py (ECCE_TEST_HOME). Exit 77
(skip) without an install, Xvfb or mosquitto_pub.
"""
import glob
import os
import re
import shutil
import socket
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps       # noqa: E402
import checks     # noqa: E402
import fixture    # noqa: E402
import isolate    # noqa: E402
import organizer_stalls_test as stalls  # noqa: E402
import xdisplay   # noqa: E402

SKIP = 77
# glibc leaves blocks in its thread cache as they were; without the cache all
# freed memory is overwritten.
FREED = {"MALLOC_PERTURB_": "165", "GLIBC_TUNABLES": "glibc.malloc.tcache_count=0"}
HOLD = 6            # s the window is held while the notice and the request arrive
# Checks per scenario; each runs in a session of its own.
SCENARIOS = {"fetch": 4, "remote": 4, "quit": 4, "queued": 4, "button": 4,
             "batch": 4, "tail": 2, "clean": 2}
CENTRAL = {"fetch": 4, "queued": 4, "others": 4}
SECOND = "seconduser"
SLOW = ("fetch", "batch", "tail", "clean")      # on the stand-in ssh


def silentMachine(work):
    """(listener, dir with an ssh that reaches only a silent local port)."""
    listener = socket.socket()
    listener.bind(("127.0.0.1", 0))
    listener.listen(64)     # the kernel accepts; nobody writes a banner
    bindir = os.path.join(work, "sshbin")
    os.makedirs(bindir)
    config = os.path.join(work, "ssh_config")
    with open(config, "w") as h:
        h.write("Host *\n  HostName 127.0.0.1\n  Port %d\n  IdentityFile none\n"
                "  UserKnownHostsFile %s/known_hosts\n"
                "  StrictHostKeyChecking yes\n" % (listener.getsockname()[1], work))
    with open(os.path.join(bindir, "ssh"), "w") as h:
        h.write('#!/bin/sh\ncase " $* " in *" -G "*|*" -O "*) ;;\n'
                '*) echo login >>"%s/logins";; esac\n'
                'exec /usr/bin/ssh -F "%s" "$@"\n' % (work, config))
    os.chmod(os.path.join(bindir, "ssh"), 0o755)
    return listener, bindir


def countedSsh(work):
    """A dir with the stand-in ssh that notes each connection as it begins."""
    bindir = os.path.join(work, "sshbegun")
    os.makedirs(bindir)
    with open(os.path.join(bindir, "ssh"), "w") as h:
        h.write('#!/bin/sh\ncase " $* " in *" -G "*|*" -O "*) ;;\n'
                '*) echo begun >>"%s/begun";; esac\n'
                'exec "%s/fakessh/ssh" "$@"\n' % (work, HERE))
    os.chmod(os.path.join(bindir, "ssh"), 0o755)
    return bindir


def state(folder, value):
    meta = os.path.join(folder, ".ecce-meta")
    text = open(meta).read()
    with open(meta, "w") as h:
        h.write(re.sub(r"(?m)^(\.\thttp://www\.emsl\.pnl\.gov/ecce:state\t[^\t\n]*\t).*$",
                       lambda m: m.group(1) + value, text))


def broker(env):
    """(mosquitto_pub's arguments, topic user, session key) for this session."""
    state = os.path.join(env["ECCE_REALUSERHOME"], ".ECCE")
    for path in glob.glob(os.path.join(state, "broker_*" + env["ECCE_SESSION_ID"])):
        values = dict(l.strip().split("=", 1) for l in open(path, errors="replace")
                      if "=" in l and not l.startswith("#"))
        key = os.path.basename(path)[len("broker_"):]
        if values.get("socket"):
            return ["--unix", values["socket"]], values["user"], key
        login = os.path.join(state, "authcache_" + key)
        if not values.get("password") and os.path.exists(login):
            values["user"], values["password"] = open(
                login).readline().rstrip("\n").split("|", 2)[1:]
        if values.get("port") and values.get("password"):
            return ["-h", values.get("host", "127.0.0.1"), "-p", values["port"],
                    "-u", values["user"], "-P", values["password"]], values["user"], key
    return None, None, None


def lines(path):
    return len(open(path).read().splitlines()) if os.path.exists(path) else 0


def until(done, seconds):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        if done():
            return True
        time.sleep(0.05)
    return bool(done())


class Session(object):
    """An Organizer with a job that runs on the machine, on its own display."""

    def __init__(self, scenario, display, data, work):
        self.name, self.work = scenario, work
        project = os.path.join(data, "users", "local", "wait")
        os.makedirs(project)
        shutil.copy(stalls.PROJECT_META, os.path.join(project, ".ecce-meta"))
        shutil.copytree(stalls.CALC, os.path.join(project, "other"))
        rundir = os.path.join(work, "runs", "job")
        os.makedirs(rundir)
        shutil.copy(os.path.join(stalls.CALC, "Outputs", "nwch.nwout"), rundir)
        stalls.runningCalc(os.path.join(project, "job"), rundir, 999999)
        for name, value in (("new", "Ready"), ("old", "Complete")):
            if scenario == {"new": "batch", "old": "clean"}[name]:
                there = os.path.join(work, "runs", name)
                os.makedirs(there)
                shutil.copy(os.path.join(stalls.CALC, "Outputs", "nwch.nwout"), there)
                stalls.runningCalc(os.path.join(project, name), there, 999999)
                state(os.path.join(project, name), value)
        self.output = os.path.join(rundir, "nwch.nwout")
        self.project = "file://" + project
        self.job = self.project + "/job"
        self.payload = os.path.join(work, "extra.txt")
        for name, text in (("extra.txt", "text\n"), ("delay", "5"), ("commands", ""),
                           ("logins", "")):
            with open(os.path.join(work, name), "w") as h:
                h.write(text)
        prefs = os.path.join(display.env()["ECCE_REALUSERHOME"], ".ECCE")
        stalls.register(prefs)
        # Without queue and time limit: Launch Selected asks for neither.
        machines = open(os.path.join(prefs, "MyMachines")).read()
        with open(os.path.join(prefs, "MyMachines"), "w") as h:
            h.write(machines.replace(":Q:TL", ""))
        self.control = tempfile.mkdtemp(prefix="cm-")   # a socket path must be short
        self.listener, sshdir = silentMachine(work)
        if scenario in SLOW:
            sshdir = countedSsh(work)
        self.org = stalls.Organizer(work)
        self.hold = os.path.join(work, "hold")
        self.env = dict(display.env(), **{
            "ECCE_TEST_ORGANIZER": self.org.path("commands"),
            "ECCE_TEST_ORGANIZER_ANSWERS": self.org.path("answers"),
            "ECCE_TEST_SLOW_REQUEST": self.hold,
            "PATH": sshdir + os.pathsep + display.env()["PATH"],
            "FAKE_SSH_DELAY_FILE": self.org.path("delay"),
            "FAKE_SSH_LOG": self.org.path("logins"),
            "FAKE_SSH_FAIL_FILE": self.org.path("fail"),
            "FAKE_SSH_ATTEMPTS": self.org.path("failed"),
            "ECCE_TEST_MESSAGES": "1",
            "ECCE_SSH_CONTROL_DIR": self.control, "ECCE_ASKPASS": "/bin/false",
            "ECCE_SSH_ASK_TIMEOUT": "6", "ECCE_FEEDBACK_STDERR": "1"})
        self.programs = []
        self.log = os.path.join(work, "organizer.log")
        self.app = self.start("ecce-organizer", log=self.log, **FREED)

    def start(self, name, *args, log=None, **env):
        out = open(log or os.path.join(self.work, name + ".log"), "w")
        p = subprocess.Popen([os.path.join(apps.WRAPPERS, name)] + list(args),
                             env=dict(self.env, **env), stdout=out,
                             stderr=subprocess.STDOUT, start_new_session=True)
        out.close()
        self.programs.append(p)
        return p

    def said(self, name):
        path = self.log if name == "organizer" else os.path.join(self.work, name + ".log")
        return open(path, errors="replace").read() if os.path.exists(path) else ""

    def finish(self, p, seconds=150):
        try:
            return p.wait(timeout=seconds)
        except subprocess.TimeoutExpired:
            return None

    def publish(self, topic, sender="test", login=None, **items):
        """Another program's message, sent through the session's broker, or
        that of another account (login) of a central broker."""
        args, user, key = broker(self.env)
        if not args:
            return False
        if login:
            args[args.index("-u") + 1] = login
            args[args.index("-P") + 1] = fixture.passwordFor(login)
            user = items.pop("under", login)
        if topic == "ecce_quit":            # a topic of one session
            topic = "session/%s/%s" % (key, topic)
        body = "".join("NAMESTART%sNAMEENDVALUESTART%sVALUEEND" % i for i in items.items())
        return subprocess.run(["mosquitto_pub", "-V", "5"] + args + ["-q", "1", "-t",
                              "ecce/%s/%s" % (user, topic), "-m", body, "-D",
                              "PUBLISH", "user-property", "sendername", sender],
                              env=self.env, timeout=20).returncode == 0

    def removed(self):
        return self.publish("ecce_url_removed", url=self.job)

    def waiting(self, before):
        """The Organizer has begun a login."""
        return until(lambda: lines(self.org.path("logins")) > before, 40)

    def held(self):
        """The window is busy for HOLD seconds: what arrives now is taken in
        one go afterwards, before any timer."""
        with open(self.hold, "w") as h:
            h.write(str(HOLD))
        self.start("ecce-annotate", self.project + "/other", "a note")
        return until(lambda: not os.path.exists(self.hold), 30)

    def survived(self, check):
        """The window still answers, and has taken the removal by now."""
        time.sleep(2)
        answer = self.org.command("counts", 60)
        check(self.app.poll() is None and re.search(r"applied=[1-9]", answer),
              self.name + ": the Organizer goes on and removes the calculation",
              "%s, status %s\n%s" % (answer, self.app.poll(), self.said("organizer")[-900:]))

    def ask(self, line):
        """A command whose answer is not waited for."""
        with open(self.org.path("commands"), "a") as h:
            h.write(line + "\n")

    def answered(self, command):
        """Its answers so far."""
        path = self.org.path("answers")
        rows = open(path).read().splitlines() if os.path.exists(path) else []
        return [r for r in rows if r.startswith(command + " ")]

    def close(self):
        for p in self.programs:
            if p.poll() is None:
                apps._terminate(p)
        self.listener.close()
        shutil.rmtree(self.control, ignore_errors=True)


def overlap(s, check):
    """A batch that ends inside the wait of a check."""
    taken = r"ECCE_TEST_MESSAGES: .* ecce_url_removed "
    begun = s.org.path("begun")
    s.org.command("treechildren " + s.project)
    before = lines(begun)
    started = s.org.command("launchselectedasync %s/new" % s.project)
    first = until(lambda: lines(begun) > before, 60)
    # What begins from now on takes long; the batch's own connection does not.
    with open(s.org.path("delay"), "w") as h:
        h.write("25")
    before = lines(begun)
    s.ask("checkonmachine " + s.job)
    second = until(lambda: lines(begun) > before, 4)
    check(started == "started" and first and second,
          "batch: the check waits while the batch runs",
          "%s %s %s\n%s" % (started, first, second, s.said("organizer")[-900:]))
    open(s.org.path("fail"), "w").close()       # the batch's next connection fails
    sent = s.removed()
    ended = until(lambda: lines(s.org.path("failed")) > 0, 30)
    time.sleep(5)
    check(sent and ended and not s.answered("checkonmachine") and
          not re.search(taken, s.said("organizer")),
          "batch: its end does not let the removal through to the check",
          "sent %s, batch failed %s, check answered %s\n%s" %
          (sent, ended, s.answered("checkonmachine"), s.said("organizer")[-900:]))
    until(lambda: s.app.poll() is not None or s.answered("checkonmachine"), 90)
    s.org.seen = lines(s.org.path("answers"))
    status = s.org.command("launchselectedstatus", 60)
    check(status.startswith("idle") and "new" in status,
          "batch: it had ended, and says why", status)
    after = until(lambda: re.search(taken, s.said("organizer")), 20)
    check(after and s.app.poll() is None and
          s.org.command("counts", 60) != "no answer",
          "batch: the removal is taken after the check, and the Organizer goes on",
          "%s, status %s\n%s" % (bool(after), s.app.poll(), s.said("organizer")[-900:]))


def windowGoes(s, check):
    """The window is destroyed while Tail or Clean waits for its login."""
    s.org.command("treechildren " + s.project)
    before = lines(s.org.path("begun"))
    s.org.command("endin 3000")
    s.ask("tail %s student %s" % (stalls.MACHINE, s.output) if s.name == "tail"
          else "cleanrundir %s/old" % s.project)
    began = until(lambda: lines(s.org.path("begun")) > before, 3)
    check(began and s.app.poll() is None, s.name + ": the wait for the machine begins",
          s.said("organizer")[-900:])
    status = s.finish(s.app, 60)
    check(status == 0, s.name + ": the window goes in the wait without a crash",
          "%s: %s" % (status, s.said("organizer")[-900:]))


def others(s, check):
    """Another user's notices during the wait, then the user's own."""
    taken = r"ECCE_TEST_MESSAGES: .* ecce_url_removed "
    s.org.command("treechildren " + s.project)
    s.org.command("select " + s.job)
    before = lines(s.org.path("logins"))
    request = s.start("ecce-fetch", s.job, "*.nwout")
    began = s.waiting(before)
    theirs = s.publish("ecce_url_removed", login=SECOND, url=s.job)
    s.publish("ecce_url_removed", login=SECOND, under=fixture.realUser(),
              url=s.job)
    check(began and theirs and request.poll() is None,
          "others: another user's notices are sent during the wait",
          "%s %s\n%s" % (began, theirs, s.said("ecce-fetch")))
    status = s.finish(request)
    check(status == 0, "others: the command gets its answer",
          "%s: %s" % (status, s.said("ecce-fetch")))
    time.sleep(3)
    check(s.org.command("counts", 60) != "no answer" and
          not re.search(taken, s.said("organizer")),
          "others: they do not reach the first user",
          s.said("organizer")[-900:])
    sent = s.removed()
    check(sent and until(lambda: re.search(taken, s.said("organizer")), 20),
          "others: the user's own notice does", s.said("organizer")[-900:])


def scenario(s, check):
    if s.name == "others":
        return others(s, check)
    if s.name == "batch":
        return overlap(s, check)
    if s.name in ("tail", "clean"):
        return windowGoes(s, check)
    s.org.command("treechildren " + s.project)
    chosen = s.org.command("select " + s.job)
    time.sleep(2)
    s.org.command("counts")                 # resets them
    before = lines(s.org.path("logins"))
    ready = chosen == "ok"
    start = "select %s\n%s" % (chosen, s.said("organizer")[-900:])
    name = s.name

    if name in ("fetch", "remote", "quit"):
        tool = "ecce-remote" if name == "remote" else "ecce-fetch"
        request = (s.start(tool, "put", "--force", s.job, s.payload) if name == "remote"
                   else s.start(tool, s.job, "*.nwout"))
        began = s.waiting(before)
        check(ready and began, name + ": the wait for the machine begins", start)
        if name == "quit":
            sent = s.publish("ecce_quit", sender="Gateway", reason="end")
        else:
            sent = s.removed()
        check(sent and request.poll() is None,
              name + ": the notice is sent during the wait", s.said(tool))
        status = s.finish(request)
        check(status == {"fetch": 0, "remote": 65, "quit": 1}[name],
              name + ": the command gets its answer", "%s: %s" % (status, s.said(tool)))
        if name == "quit":
            status = s.finish(s.app, 60)
            check(status == 0, "quit: the Organizer ends without a crash",
                  "%s: %s" % (status, s.said("organizer")))
            return
    else:
        held = s.held()
        sent = s.removed()
        if name == "queued":
            request = s.start("ecce-remote", "put", "--force", s.job, s.payload)
        else:
            with open(s.org.path("commands"), "a") as h:
                h.write("progresspress 1\n")
        check(ready and held and sent, name + ": the removal comes just before", start)
        check(s.waiting(before), name + ": the wait for the machine begins",
              s.said("organizer"))
        if name == "queued":
            status = s.finish(request)
            check(status == 65, "queued: the command gets its answer",
                  "%s: %s" % (status, s.said("ecce-remote")))
        else:
            until(lambda: s.app.poll() is not None or
                  "FEEDBACK: job: " in s.said("organizer"), 90)
            rows = open(s.org.path("answers")).read().splitlines()
            pressed = [r for r in rows if r.startswith("progresspress")]
            s.org.seen = len(rows)
            check(pressed == ["progresspress 1: alive"],
                  "button: the progress box outlives its own click",
                  "%s\n%s" % (pressed, s.said("organizer")[-900:]))
    s.survived(check)


class Client(object):
    """The display of a -remote client whose central server is this run's own
    state directory; the client has a home and an ECCE_HOME of its own."""

    def __init__(self, server, display):
        self.server, self.display = server.env(), display
        self.home = os.path.join(self.server["ECCE_REALUSERHOME"], "client")
        self.own = {"ECCE_REALUSERHOME": self.home}

    def env(self):
        return dict(self.display.env(), **self.own)

    def tool(self, name, *args, env=None):
        p = subprocess.run([os.path.join(apps.INSTALL, "bin", name)] + list(args),
                           env=env or self.env(), stdout=subprocess.PIPE,
                           stderr=subprocess.STDOUT, timeout=180)
        text = p.stdout.decode("utf-8", "replace")
        if p.returncode:
            print("%s %s: %d\n%s" % (name, " ".join(args), p.returncode, text[-900:]))
        return p.returncode == 0

    def start(self):
        ready = (self.tool("ecce-remote-setup", "--server", env=self.server) and
                 self.tool("ecce-dataserver-start", env=self.server))
        user, port = fixture.realUser(), fixture.dataserverPort()
        fixture.ensureRealUserAccount()
        ready = ready and self.tool(
            "ecce-dataserver-adduser", "-b", SECOND, fixture.passwordFor(SECOND),
            "Second", "User", env=self.server)
        ready = ready and self.tool("ecce-gateway-start", env=self.server)
        shutil.rmtree(self.home, ignore_errors=True)
        state = os.path.join(self.home, ".ECCE")
        os.makedirs(state)
        self.own["ECCE_HOME"] = isolate.homeOverlay(apps.INSTALL, self.home, port)
        ready = ready and self.tool("ecce-remote-setup", "localhost", str(port))
        self.own["ECCE_REMOTE_SERVER"] = "1"
        # What the gateway keeps of the login it asks for.
        login = os.path.join(state, "authcache_" + os.path.basename(
            subprocess.run(["bash", "-c", '. "$0" && ecce_broker_file',
                            os.path.join(apps.INSTALL, "bin", "ecce-session-lib.sh")],
                           env=self.env(), stdout=subprocess.PIPE,
                           timeout=30).stdout.decode().strip())[len("broker_"):])
        with open(login, "w") as h:
            h.write("http://localhost:%d/|%s|%s\n"
                    % (port, user, fixture.passwordFor(user)))
        os.chmod(login, 0o600)
        return ready and self.tool("ecce-gateway-start")

    def stop(self):
        self.tool("ecce-gateway-stop")
        self.tool("ecce-gateway-stop", env=self.server)
        self.tool("ecce-dataserver-stop", env=self.server)


def central(names):
    check = checks.Checks(sum(CENTRAL[n] for n in names),
                          "login wait notices, central broker")
    for name in names:
        work = tempfile.mkdtemp(prefix="loginwait-",
                                dir=os.environ.get("ECCE_REALUSERHOME"))
        data = os.path.join(work, "data")
        os.makedirs(os.path.join(data, "users", "local"))
        os.environ["ECCE_LOCAL_DATA"] = data
        with xdisplay.Display() as server, xdisplay.Display() as display:
            client, session = Client(server, display), None
            try:
                if client.start():
                    session = Session(name, client, data, work)
                    scenario(session, check)
            finally:
                if session:
                    session.close()
                client.stop()
        shutil.rmtree(work, ignore_errors=True)
    return check.report()


def main():
    remote = "--central" in sys.argv
    names = ([n for n in sys.argv[1:] if n != "--central"] or
             list(CENTRAL if remote else SCENARIOS))
    if not os.path.exists(os.path.join(apps.WRAPPERS, "ecce-organizer")):
        print("SKIP: no ecce-organizer under %s" % apps.WRAPPERS)
        return SKIP
    for tool in ("Xvfb", "mosquitto_pub"):
        if not shutil.which(tool):
            print("SKIP: no " + tool)
            return SKIP
    try:
        settings = isolate.apply(apps.INSTALL)
    except isolate.IsolationError as exc:
        print("refusing to run: %s" % exc)
        return 1
    print(isolate.describe(settings))
    os.environ["ECCE_NO_REAP"] = "1"
    os.environ["GTK_THEME"] = "Adwaita"
    if remote:
        return central(names)
    check = checks.Checks(sum(SCENARIOS[n] for n in names), "login wait notices")
    for name in names:
        work = tempfile.mkdtemp(prefix="loginwait-",
                                dir=os.environ.get("ECCE_REALUSERHOME"))
        data = os.path.join(work, "data")
        os.makedirs(os.path.join(data, "users", "local"))
        os.environ["ECCE_LOCAL_DATA"] = data
        with xdisplay.Display() as display:
            tools = os.path.join(apps.INSTALL, "bin")
            subprocess.run([os.path.join(tools, "ecce-gateway-start")],
                           env=display.env(), timeout=180)
            session = None
            try:
                session = Session(name, display, data, work)
                scenario(session, check)
            finally:
                if session:
                    session.close()
                subprocess.run([os.path.join(tools, "ecce-gateway-stop")],
                               env=display.env(), timeout=120)
        shutil.rmtree(work, ignore_errors=True)
    return check.report()


if __name__ == "__main__":
    sys.exit(main())
