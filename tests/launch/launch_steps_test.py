#!/usr/bin/env python3
"""The joined steps of a launch over ssh, and what a batch keeps (#1504).

Run by launch_steps_test.sh (test sshd, private ~/.ssh).  With the real Launch
on a real ssh login: old results that cannot be put aside, a status file that
cannot be removed, very many files, a scratch folder whose name holds a marker;
then which answers about the machine a batch asks for once, and what drops
them.  Last, --batch N calculations go through the Organizer's Launch Selected
with --delay seconds added to each ssh session; time and sessions are printed.

Exit status 77 (CTest SKIP) without Xvfb or the built binaries.
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tests", "apps"))

import harness  # noqa: E402
from harness import say  # noqa: E402

HOST, USER = "sshsteps", "bashuser"
failures = []


def check(ok, what):
    say("  %s %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        failures.append(what)
    return ok


def remote(script):
    """Runs script there on a login of its own; its output."""
    r = subprocess.run(["/usr/bin/ssh", "-S", "none", "-l", USER, HOST, "sh"], input=script,
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=120)
    return r.stdout.strip()


class Steps:
    def __init__(self, build, keep, delay):
        s = self.s = harness.Session(build, "launchsteps", {"NWChem": "/bin/true"}, local=True, keep=keep)
        self.build = build
        self.sessions = os.path.join(s.state, "ssh-sessions")
        wrap = os.path.join(s.state, "sshbin")
        os.makedirs(wrap, exist_ok=True)
        with open(os.path.join(wrap, "ssh"), "w") as h:
            h.write('#!/bin/sh\ncase " $* " in *" -G "*|*" -O "*|*" -M"*|*" -N"*) ;; *) echo x >> "%s"; '
                    '[ -z "$ECCE_TEST_SSH_DELAY" ] || sleep "$ECCE_TEST_SSH_DELAY" ;; esac\n'
                    'exec /usr/bin/ssh "$@"\n' % self.sessions)
        os.chmod(os.path.join(wrap, "ssh"), 0o755)
        self.control = os.path.join(os.environ.get("XDG_RUNTIME_DIR") or s.state, "els%d" % os.getpid())
        os.makedirs(self.control, 0o700, exist_ok=True)
        # The job store and monitor inherit these too.
        os.environ["PATH"] = wrap + os.pathsep + os.environ["PATH"]
        os.environ["ECCE_SSH_CONTROL_DIR"] = self.control
        self.delay = delay
        # A python3 there that tells when Launch asks for its version, and a
        # program found only through the start-up file.
        remote("rm -rf ~/steps ~/bin ~/bin2; mkdir -p ~/steps ~/bin ~/bin2 ~/prog\n"
               "cat > ~/bin/python3 <<'X'\n#!/bin/sh\ncase \"$*\" in *'version_info >='*) echo x >> ~/asked ;; esac\n"
               "exec /usr/bin/python3 \"$@\"\nX\n"
               "printf '#!/bin/sh\\ntrue\\n' > ~/prog/stepsprog; chmod 755 ~/bin/python3 ~/prog/stepsprog\n"
               "cp ~/bin/python3 ~/bin2/")
        self.register()
        self.envFile()
        self.deck = os.path.join(s.state, "steps.nw")
        with open(self.deck, "w") as h:
            h.write("start steps\ngeometry\n  He 0 0 0\nend\nbasis\n  * library sto-3g\nend\ntask scf\n")
        self.n = 0

    def register(self, path="bin"):
        self.s.registerMachine("steps", "Shell", {"NWChem": "stepsprog"}, host=HOST, config={
            "xappsPath": "/home/%s/%s" % (USER, path), "sourceFile": "/home/%s/steps.env" % USER})

    def envFile(self, there=True):
        remote("echo 'export PATH=$PATH%s' > ~/steps.env" % (":$HOME/prog" if there else ""))

    def create(self, extra=()):
        """A calculation and the folder it runs in."""
        self.n += 1
        name = "step%d" % self.n
        rc, out = self.s.driver("create", self.s.userUrl(), name, "nwchem_es", self.deck, "nwchem.nw", "steps",
                                "/home/%s/steps" % USER, USER, "procs=1", "nodes=1", *extra)
        if rc:
            say(out)
            raise RuntimeError("cannot create " + name)
        url = out.strip().splitlines()[-1]
        project = url.split("/")[-2]
        return url, "/home/%s/steps/%s/%s" % (USER, project, name)

    def launch(self, url, **kw):
        rc, out = self.s.driver("launch", url, timeout=400, **kw)
        return rc, out

    def asked(self):
        n = remote("wc -l < ~/asked 2>/dev/null; rm -f ~/asked")
        return int(n) if n.isdigit() else 0

    def faults(self):
        say("old results that cannot be put aside")
        url, d = self.create()
        remote("mkdir -p %s/ecce.out.old; echo precious > %s/ecce.out; echo OLD > %s/.ecce.status" % (d, d, d))
        rc, out = self.launch(url)
        m = re.search(r"run directory: (\S+)", out)
        if m and m.group(1) != d:
            raise RuntimeError("the job ran in %s, not in %s" % (m.group(1), d))
        check(rc != 0 and "could not be added to" in out, "the launch stops and says so")
        check(remote("cat %s/ecce.out" % d) == "precious", "the old results are still there")
        if rc == 0:
            say(out[-600:])

        say("a status file that cannot be removed")
        url, d = self.create()
        remote("mkdir -p %s/.ecce.status; echo x > %s/a.desc" % (d, d))
        rc, out = self.launch(url)
        check(rc != 0 and ".ecce.status" in out, "the launch stops and names it")

        say("putting two files aside takes 20 s each")
        url, d = self.create()
        remote("mkdir -p %s; cd %s; echo one > nwchem.nwout; echo two > ecce.out; echo OLD > .ecce.status\n"
               "cat > ~/bin/cat <<'X'\n#!/bin/sh\ncase \"$1\" in *out) sleep 20 ;; esac\nexec /bin/cat \"$@\"\nX\n"
               "chmod 755 ~/bin/cat" % (d, d))
        rc, out = self.launch(url)
        remote("rm -f ~/bin/cat")
        left = remote("cd %s; cat *.old; [ \"$(cat .ecce.status 2>/dev/null)\" = OLD ] && echo STALE" % d)
        check(rc == 0 and left.split() == ["two", "one"] or left.split() == ["one", "two"],
              "both are in their .old files and the status is gone (%s)" % left.split())

        many = "i=0; while [ $i -lt 11000 ]; do : > %s/$i" + "x" * 230 + ".desc; i=$((i+1)); done; "
        for rerun in (False, True):
            say("11000 long names%s" % (", rerun" if rerun else ""))
            url, d = self.create()
            if rerun:
                # Only a calculation that has run can be reset.
                self.launch(url)
                self.s.waitState(url, 60)
                rc, out = self.s.driver("rerun", url)
                check(rc == 0, "reset for a rerun")
            remote("mkdir -p %s; echo OLD > %s/.ecce.status; echo o > %s/own.txt; " % (d, d, d) + many % d)
            rc, out = self.launch(url)
            left = remote("cd %s; ls | grep -c desc; cat .ecce.status 2>/dev/null; ls own.txt 2>/dev/null" % d).split()
            check(rc == 0 and left[:1] == ["0"] and "OLD" not in left, "all removed, and the status (%s)" % left[:3])
            check(("own.txt" in left) != rerun, "another file %s" % ("goes too" if rerun else "stays"))
            remote("rm -rf " + d)

        say("a scratch folder that cannot be made, with a marker in its name")
        for name in ("ECCE-DIR-OK", "x"):
            url, d = self.create(("scratch=/root/" + name,))
            rc, out = self.launch(url)
            check(rc != 0 and "/root/%s" % name in out and "cannot be created" in out, "/root/%s is refused" % name)

    def kept(self):
        def batch(n, between="true"):
            urls = [self.create()[0] for _ in range(n)]
            self.asked()
            rc, out = self.s.driver("launchall", "between=" + between, *urls, timeout=400)
            check(rc == 0, "%d launched" % n)
            if rc:
                say(out[-900:])
            return self.asked(), [p.count("launch warning") for p in out.split("=== launch")[1:]], out

        say("answers a batch keeps")
        n, warned, out = batch(3)
        check(n == 1, "nothing changed: the machine is asked once for 3 (%d)" % n)
        check(warned == [0, 0, 0], "no warning (%s)" % warned)
        again = os.path.join(self.s.state, ".ECCE", "CONFIG.steps")
        n, warned, out = batch(2, "sed -i '/xappsPath/s,/bin$,/bin2,' " + again)
        check(n == 2, "another path in the registration: asked again (%d)" % n)
        self.register()
        ssh = "/usr/bin/ssh -S none -l %s %s " % (USER, HOST)
        n, warned, out = batch(2, ssh + "\"echo 'export PATH=/usr/bin:/bin' > steps.env\"")
        check(warned == [0, 1], "a changed start-up file: the second is warned (%s)" % warned)
        self.envFile()
        n, warned, out = batch(2, "for s in %s/*; do [ ! -S $s ] || /usr/bin/ssh -S $s -O exit x; done 2>/dev/null; true"
                               % self.control)
        check(n == 2, "a new connection: asked again (%d)" % n)

    def batch(self, count):
        """Launch Selected in the Organizer: (seconds, sessions, times asked)."""
        import xdisplay
        s = self.s
        harness.link(os.path.join(self.build, "organizer"), os.path.join(s.home, "bin", "organizer"))
        wrappers = os.path.join(s.state, "wrappers")
        shutil.rmtree(wrappers, ignore_errors=True)
        shutil.copytree(os.path.join(self.build, "wrappers"), wrappers)
        for f in os.listdir(wrappers):
            os.chmod(os.path.join(wrappers, f), 0o755)
        urls = [self.create()[0] for _ in range(count)]
        cmds, olog = os.path.join(s.state, "organizer-commands"), os.path.join(s.state, "organizer.log")
        open(cmds, "w").close()
        with xdisplay.Display() as display:
            env = s.env({"DISPLAY": display.name, "ECCE_TEST_ORGANIZER": cmds,
                         "ECCE_TEST_SSH_DELAY": str(self.delay)})
            env["PATH"] = wrappers + os.pathsep + env["PATH"]
            org = subprocess.Popen([os.path.join(wrappers, "ecce-organizer")], env=env,
                                   cwd=os.path.join(s.home, "bin"), stdout=open(olog, "w"),
                                   stderr=subprocess.STDOUT, start_new_session=True)
            try:
                def send(line, timeout=900):
                    with open(cmds, "a") as h:
                        h.write(line + "\n")
                    end = time.time() + timeout
                    while time.time() < end and org.poll() is None:
                        for t in open(olog, errors="replace").read().splitlines():
                            if t.startswith("ECCE_TEST_ORGANIZER: %s: " % line):
                                return t[len("ECCE_TEST_ORGANIZER: %s: " % line):]
                        time.sleep(0.1)
                    return "no answer"
                send("launchselectedstatus", 60)
                self.asked()
                open(self.sessions, "w").close()
                t = time.time()
                ans = send("launchselected " + " ".join(urls))
                t = time.time() - t
                n = len(open(self.sessions).read().split())
            finally:
                org.terminate()
                org.wait(30)
        states = [s.state_of(u) for u in urls]
        check(all(x not in ("ready", "") for x in states), "%d submitted by the Organizer (%s)" % (count, ans[:160]))
        return t, n, self.asked()


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build")
    ap.add_argument("--keep", action="store_true")
    ap.add_argument("--only", default="", help="faults, kept or batch")
    ap.add_argument("--batch", type=int, default=3)
    ap.add_argument("--delay", type=float, default=0.1)
    ap.add_argument("--measure", action="store_true", help="print the batch, check only that all go")
    args = ap.parse_args()
    build = harness.buildtree.find(args.build)
    if not shutil.which("Xvfb"):
        harness.skip("Xvfb is not installed")
    harness.prerequisites(build, ())
    t = Steps(build, args.keep, args.delay)
    try:
        if not t.s.services(True):
            check(False, "services came up")
            return 1
        if args.only in ("", "faults"):
            t.faults()
        if args.only in ("", "kept"):
            t.kept()
        if args.only in ("", "batch"):
            sec, n, asked = t.batch(args.batch)
            say("  TABLE %d jobs: %.1f s, %d ssh sessions (monitors included), machine asked %d times"
                % (args.batch, sec, n, asked))
            if not args.measure:
                check(asked == 1, "the Organizer's batch asks the machine once")
    finally:
        t.s.stop()
        for f in os.listdir(t.control):
            subprocess.run(["/usr/bin/ssh", "-S", os.path.join(t.control, f), "-O", "exit", "x"],
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        shutil.rmtree(t.control, ignore_errors=True)
    say("%d failure(s)" % len(failures))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
