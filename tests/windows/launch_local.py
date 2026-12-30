#!/usr/bin/env python3
"""Local job end to end on Windows, with no GUI (#133).

launchjob create/launch -> gensub job script (sh) -> a stub "mopac" ->
eccejobmaster/eccejobstore/eccejobmonitor -> state on the local data folder.
Run from MSYS2 UCRT64 python (b.bat) on the VM:

    python3 tests/windows/launch_local.py complete|cancel [--build DIR]
        [--mopac C:/path/to/mopac.exe --deck water.mop]
"""
import argparse
import glob
import os
import shutil
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
DECK = os.path.join(REPO, "tests", "e2e", "fixtures", "mopac", "mos", "mopac.mop")
OUT = os.path.join(REPO, "tests", "parsers", "fixtures", "mopac", "ch4_force.out")
FINAL = ("completed", "loaded", "failed", "killed", "unsuccessful", "system_failure")


# The log is piped: without this, a path with Ł stops the test at print.
sys.stdout.reconfigure(encoding="utf-8", errors="replace")


def say(t):
    print(t, flush=True)


class S:
    def __init__(self, build, state):
        self.build, self.state = build, state
        self.fail = []
        shutil.rmtree(state, ignore_errors=True)
        for d in (".ECCE", "tmp", "jobs"):
            os.makedirs(os.path.join(state, d))
        self.env = dict(os.environ)
        # WINTEST_HOME: an install tree (packaging/windows) instead of the checkout;
        # WINTEST_BASE_PATH: the PATH to start from, e.g. one without MSYS2's usr\bin.
        home = os.environ.get("WINTEST_HOME", REPO).replace("\\", "/")
        base_path = os.environ.get("WINTEST_BASE_PATH", os.environ["PATH"])
        self.env.update({
            "ECCE_HOME": home, "ECCE_REALUSERHOME": state,
            "ECCE_REALUSER": "andy", "HOST": "localhost",
            "ECCE_TMPDIR": os.path.join(state, "tmp"),
            "ECCE_LOCAL_DATA": os.path.join(state, "localdata"),
            "ECCE_SESSION_ID": "00c0ffee0000beef",
            "PATH": os.pathsep.join(([os.environ["WINTEST_PATH"]]
                                     if "WINTEST_PATH" in os.environ else []) +
                                    [os.path.join(home, "scripts"),
                                     os.path.join(home, "scripts", "parsers"),
                                     build, base_path]),
        })
        for k in ("ECCE_TMPDIR", "ECCE_LOCAL_DATA"):
            self.env[k] = self.env[k].replace("\\", "/")
        if "NO_MESSAGING" in os.environ.get("WINTEST", ""):
            self.env["ECCE_NO_MESSAGING"] = "1"
        for k in ("ECCE_TRANSPORT", "DISPLAY"):
            self.env.pop(k, None)

    def check(self, ok, what):
        say("  %s %s" % ("ok  " if ok else "FAIL", what))
        if not ok:
            self.fail.append(what)
        return ok

    def drv(self, *a, timeout=180):
        r = subprocess.run([os.path.join(self.build, "launchjob.exe"),
                            "-pipe", os.devnull] + list(a), env=self.env,
                           cwd=self.build, stdout=subprocess.PIPE,
                           stderr=subprocess.STDOUT, timeout=timeout)
        return r.returncode, r.stdout.decode("utf-8", "replace")

    def last(self, *a):
        rc, out = self.drv(*a)
        return out.strip().splitlines()[-1] if out.strip() else ""

    def wait(self, url, secs, want=FINAL):
        st, end = "", time.time() + secs
        while time.time() < end:
            st = self.last("state", url)
            if st in want:
                break
            time.sleep(1)
        return st


def procs():
    """MSYS process table rows (pid, ppid, pgid, winpid, command) from `ps -W -l`."""
    # An MSYS install sees only its own processes: with a bundled shell, use its ps.
    ps = os.path.join(os.environ.get("WINTEST_HOME", ""), "usr", "bin", "ps.exe")
    if not os.path.exists(ps):
        ps = "ps"
    out = subprocess.run([ps, "-W", "-l"], stdout=subprocess.PIPE).stdout
    rows = []
    for line in out.decode("utf-8", "replace").splitlines()[1:]:
        f = line.split()
        if f and not f[0].isdigit():
            f = f[1:]
        if len(f) >= 8 and f[0].isdigit():
            rows.append((f[0], f[1], f[2], f[3], " ".join(f[7:])))
    return rows


def which(s, prog):
    """prog on the PATH the job gets (s.env), not on this script's own."""
    return shutil.which(prog, path=s.env["PATH"]) or prog


def mqtt_tool(s, prog):
    """mosquitto_sub/pub: the package has none (#1166), so WINTEST_MQTT_BIN
    names a folder holding them with their DLLs (MSYS2's ucrt64\\bin)."""
    d = os.environ.get("WINTEST_MQTT_BIN")
    return (shutil.which(prog, path=d) if d else None) or which(s, prog)


def broker(s, what):
    """The built-in broker (#990), as the Organizer runs it: `eccebroker --session`
    writes the session's broker file; closing its stdin stops it.  Returns the
    parsed broker file.  WINTEST_BROKER names eccebroker.exe (default: the
    build tree's)."""
    global _broker
    if what == "stop":
        if _broker:
            _broker.stdin.close()
            try:
                _broker.wait(timeout=60)
            except subprocess.TimeoutExpired:
                _broker.kill()
        return {}
    exe = os.environ.get("WINTEST_BROKER") or os.path.join(REPO, "build", "eccebroker.exe")
    env = dict(s.env, ECCE_NO_MESSAGING="", ECCE_REALUSERHOME=s.state)
    _broker = subprocess.Popen([exe, "--session", "2"], env=env, stdin=subprocess.PIPE,
                               stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    say(_broker.stdout.readline().decode("utf-8", "replace").strip())
    cfg = {}
    f = os.path.join(s.state, ".ECCE", "broker_%s_%s" % (s.env["HOST"], s.env["ECCE_SESSION_ID"]))
    if os.path.exists(f):
        for line in open(f, encoding="utf-8"):
            if "=" in line:
                k, v = line.strip().split("=", 1)
                cfg[k] = v
    return cfg


_broker = None


def stub(state, delay):
    path = os.path.join(state, "stubmopac")
    with open(path, "w", newline="\n", encoding="utf-8") as h:
        h.write("#!/bin/sh\necho \"stub args: $*\" >> '%s/stub.log'\nsleep %d\n"
                "cat '%s' > mopac.out\n" % (state.replace("\\", "/"), delay,
                              OUT.replace("\\", "/")))
    return path.replace("\\", "/")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("case", choices=("complete", "cancel"))
    ap.add_argument("--build", default=os.path.join(REPO, "build"))
    ap.add_argument("--state", default=os.path.expanduser("~/launchtest"))
    # A real MOPAC instead of the stub, and its input deck (acceptance runs).
    ap.add_argument("--mopac")
    ap.add_argument("--deck", default=DECK)
    a = ap.parse_args()
    # Forward slashes: paths reach sh scripts, where a backslash is an escape.
    s = S(os.path.abspath(a.build).replace("\\", "/"),
          os.path.abspath(a.state).replace("\\", "/"))
    st = s.state.replace("\\", "/")
    with open(os.path.join(st, ".ECCE", "CONFIG.localhost"), "w", newline="\n", encoding="utf-8") as h:
        h.write("MOPAC: %s\n" % (a.mopac.replace("\\", "/") if a.mopac else
                                  stub(st, 2 if a.case == "complete" else 300)))
    cfg = {}
    sub = None
    if "NO_MESSAGING" not in os.environ.get("WINTEST", ""):
        cfg = broker(s, "start")
        if not s.check(cfg.get("port") and cfg.get("password"), "broker started, login in broker file"):
            return 1
        base = [mqtt_tool(s, "mosquitto_sub"), "-h", cfg["host"], "-p", cfg["port"], "-V", "5", "-t", "ecce/#", "-v"]
        s.sublog = os.path.join(st, "sub.log")
        sub = subprocess.Popen(base + ["-u", cfg["user"], "-P", cfg["password"]],
                               stdout=open(s.sublog, "w"), stderr=subprocess.STDOUT)
        anon = subprocess.run(base + ["-W", "5"], stdout=subprocess.PIPE,
                              stderr=subprocess.STDOUT)
        say("anonymous subscriber: rc=%d %s" % (anon.returncode, anon.stdout.decode().strip()))
        s.check(anon.returncode != 0 and b"not authori" in anon.stdout.lower(),
                "subscription without the password is refused")
        # A publish to another user's topic: only QoS 1 and MQTT 5 report the denial (PUBACK 135).
        def pub(topic):
            r = subprocess.run([mqtt_tool(s, "mosquitto_pub"), "-h", cfg["host"], "-p", cfg["port"], "-u", cfg["user"],
                                "-P", cfg["password"], "-V", "5", "-q", "1", "-d", "-t", topic, "-m", "x"],
                               stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=20)
            return [l for l in r.stdout.decode("utf-8", "replace").splitlines() if "PUBACK" in l]
        own, other = pub("ecce/%s/probe" % cfg["user"]), pub("ecce/someone_else/probe")
        say("publish to own topic: %s; to another user's topic: %s" % (own, other))
        # match the reason code itself: the random client id can contain "135"
        s.check(own and "RC:0)" in own[0],
                "publish below the user's own topic is accepted")
        s.check(other and "RC:135)" in other[0], "publish to another user's topic is denied by the ACL (PUBACK 135)")
    url = s.userUrl = "file://%s/localdata/users/local" % st
    rc, out = s.drv("create", url, "wintest", "mopac_es", a.deck, "mopac.mop",
                    "localhost", st + "/jobs", "andy")
    say(out)
    if not s.check(rc == 0, "calculation created"):
        return 1
    calc = out.strip().splitlines()[-1]
    rc, out = s.drv("launch", calc)
    say(out)
    s.check(rc == 0, "Launch ran to the end")
    jobid = s.last("jobid", calc)
    say("job id: " + jobid)
    if a.case == "complete":
        state = s.wait(calc, 120)
        s.check(state in ("completed", "loaded"), "state completed (%s)" % state)
        s.check("TE" in s.drv("props", calc)[1].split(), "TE property parsed")
    else:
        time.sleep(10)
        grp = [p for p in procs() if p[2] == jobid]
        say("process group %s before cancel:" % jobid)
        for p in grp:
            say("  pid %s ppid %s pgid %s winpid %s %s" % p)
        s.check(len(grp) >= 2, "job's process group has its processes (%d)" % len(grp))
        rc, out = s.drv("kill", calc)
        say(out)
        state = s.wait(calc, 120)
        s.check(state == "killed", "state killed (%s)" % state)
        time.sleep(3)
        left = [p for p in procs() if p[2] == jobid or p[0] == jobid]
        say("process group %s after cancel: %d processes" % (jobid, len(left)))
        for p in left:
            say("  pid %s ppid %s pgid %s winpid %s %s" % p)
        s.check(not left, "no process of the job left")
        say("all sleep/stub processes now: %s" % [p for p in procs() if "sleep" in p[4] or "stub" in p[4]])
        for f in glob.glob(os.path.join(st, "jobs", "**", ".ecce.status"), recursive=True):
            code = open(f, encoding="utf-8").read().strip()
            say("%s: %s" % (f, code))
            s.check(code == "302", ".ecce.status is 302")
    if sub:
        time.sleep(2)
        sub.terminate()
        sub.wait()
        seen = open(s.sublog, encoding="utf-8", errors="replace").read()
        lines = [l for l in seen.splitlines() if l.startswith("ecce/")]
        say("broker messages seen by the subscriber: %d" % len(lines))
        for l in lines[:12]:
            say("  " + l[:150])
        s.check(any("state" in l for l in lines), "state messages arrived via the broker")
        broker(s, "stop")
    say("")
    say("FAILED: " + "; ".join(s.fail) if s.fail else "PASSED")
    return 1 if s.fail else 0


if __name__ == "__main__":
    sys.exit(main())
