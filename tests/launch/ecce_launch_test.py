#!/usr/bin/env python3
"""ecce-launch (#687): the command line launches Ready calculations inside
the running Organizer's session.

Two Ready calculations (one given as a path, one as a URL) and one that is
already submitted go to `ecce-launch` against an isolated session with the
Organizer running; each gets its line and the exit status is 1. A second
call on the launched ones is refused. Without a session the command says so
and exits 2.

    tests/launch/ecce_launch_test.py [--build DIR] [--keep] [--gdb]

--gdb runs the Organizer under gdb, so a crash leaves its stack in the
Organizer log, which a failed run prints.

Exit status 77 (CTest SKIP) without Xvfb or the built binaries.
"""

import argparse
import os
import re
import shutil
import signal
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tests", "apps"))

import harness  # noqa: E402
from harness import say  # noqa: E402

failures = []


def check(ok, what):
    say("  %s %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        failures.append(what)
    return ok


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", help="the build tree (default: $ECCE_TEST_BUILD, else build-cmake)")
    ap.add_argument("--keep", action="store_true")
    ap.add_argument("--gdb", action="store_true")
    args = ap.parse_args()
    build = harness.buildtree.find(args.build)

    if not shutil.which("Xvfb"):
        harness.skip("Xvfb is not installed")
    harness.prerequisites(build, ())
    if not os.access(harness.buildtree.exe(os.path.join(build, "organizer")), os.X_OK):
        harness.buildtree.missing("organizer is not built in %s" % build)
    exe = os.path.join(build, "ecce-launch")
    if not os.access(exe, os.X_OK):
        say("FAIL: ecce-launch is not built in %s" % build)
        return 1
    import xdisplay

    s = harness.Session(build, "ecce-launch", {"CP2K": "/bin/true"},
                        local=True, keep=args.keep)
    harness.link(os.path.join(build, "organizer"),
                 os.path.join(s.home, "bin", "organizer"))
    gw = os.path.join(REPO, "packaging", "gateway")
    for name in os.listdir(gw):
        if name.startswith("ecce-"):
            harness.link(os.path.join(gw, name), os.path.join(s.home, "bin", name))
    wrappers = os.path.join(s.state, "wrappers")
    shutil.rmtree(wrappers, ignore_errors=True)
    shutil.copytree(os.path.join(build, "wrappers"), wrappers)
    for entry in os.listdir(wrappers):
        os.chmod(os.path.join(wrappers, entry), 0o755)
    if args.gdb:
        orgWrapper = os.path.join(wrappers, "ecce-organizer")
        text = open(orgWrapper).read()
        call = '"$ECCE_HOME/bin/organizer" "$@"'
        if call not in text:
            say("FAIL: --gdb: the Organizer wrapper has no line %s" % call)
            return 1
        with open(orgWrapper, "w") as h:
            h.write(text.replace(call, 'gdb -q -batch -ex run -ex "thread apply all bt" '
                                       '--args ' + call))
    s.registerMachine("localhost", "Shell", {"CP2K": "/bin/true"})
    #  #741: a staged Slurm machine without the TL capability stops after the
    #  settings are worked out; its entry passes no time limit.
    s.registerMachine("notl", "Slurm", {"CP2K": "/bin/true"},
                      config={"userSubmit": "true"})
    #  #1375: never launched before the default-core-count check; staged, so
    #  it stops after the settings are stored.
    s.registerMachine("dflt", "Slurm", {"CP2K": "/bin/true"}, size="16:1",
                      config={"userSubmit": "true"})
    #  #1464: GPU queues; read when the Organizer starts, so written now.
    with open(os.path.join(s.state, ".ECCE", "dflt.Q"), "a") as h:
        h.write("normal|maxGpus: 4\ndebug|maxGpus: 1\n")
    mym = os.path.join(s.state, ".ECCE", "MyMachines")
    lines = open(mym).read().splitlines()
    with open(mym, "w") as h:
        for l in lines:
            h.write((l.replace(":TL", "") if l.startswith("notl\t") else l) + "\n")
    with open(os.path.join(s.state, ".ECCE", "MachPrefs"), "w") as h:
        for m in ("notl", "localhost", "dflt"):
            rd = os.path.join(s.state, "run-" + m)
            h.write("%s:\t%s|ssh|normal|%s|%s|acct-%s|%d|1|60|0|0|1\n"
                    % (m, s.user(), rd, rd, "1", 4 if m == "dflt" else 1))
    work = os.path.join(s.state, "decks")
    rundir = os.path.join(s.state, "run")
    os.makedirs(work, exist_ok=True)
    os.makedirs(rundir, exist_ok=True)
    deck = os.path.join(work, "a.cp2kin")
    open(deck, "w").write("&GLOBAL\n  RUN_TYPE ENERGY\n&END GLOBAL\n")

    display = org = None
    try:
        if not s.services(True):
            check(False, "services came up")
            return 1
        urls = {}
        #  Made before the Organizer starts, moved into a new study folder
        #  after it has read the tree (#721).
        late_url, out = s.create("late", "cp2k_es", deck, "cp2k.cp2kin", rundir,
                                 extra=("procs=1", "queue=normal", "nodes=1",
                                        "wall=0 1:0"))
        if not check(late_url is not None, "calculation late created"):
            say(out)
            return 1
        late_dir = late_url[len("file://"):]
        late_hold = os.path.join(s.state, "late-hold")
        shutil.move(late_dir, os.path.join(late_hold))
        for name in ("one", "two", "gone"):
            #  #742: annotation= on create is stored as the Annotation.
            url, out = s.create(name, "cp2k_es", deck, "cp2k.cp2kin", rundir,
                                extra=("procs=1", "queue=normal", "nodes=1",
                                       "wall=0 1:0")
                                + (("annotation=made by create",)
                                   if name == "one" else ()))
            if not check(url is not None, "calculation %s created" % name):
                say(out)
                return 1
            urls[name] = url
        #  "gone" is submitted outside the Organizer first: not Ready any more.
        rc, out = s.launch(urls["gone"])
        st = s.waitState(urls["gone"], seconds=120,
                         want=harness.FINAL_STATES + ("submitted", "running"))
        check(st not in ("ready", "created", ""), "gone is no longer ready (%s)" % st)

        def run(*argv, **kw):
            r = subprocess.run([exe] + list(argv), env=s.env(kw.get("env")),
                               stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                               timeout=120)
            return r.returncode, r.stdout.decode("utf-8", "replace"), \
                r.stderr.decode("utf-8", "replace")

        #  No session: said so, nothing launched.
        empty = tempfile.mkdtemp(prefix="ecce-launch-nosession-")
        try:
            rc, out, err = run(urls["one"], env={
                "ECCE_SESSION_ID": "0123456789abcdef",
                "ECCE_REALUSERHOME": empty})
        finally:
            shutil.rmtree(empty, ignore_errors=True)
        check(rc == 2 and "ECCE is not running: start ECCE first" in err,
              "without a session: exit 2 and the message (rc=%s %r)" % (rc, err))
        check(s.state_of(urls["one"]) == "ready", "nothing was launched without a session")

        #  #897: the broker runs but no Organizer acknowledges (the ack comes
        #  from the Organizer's messaging thread, so silence means none is there).
        rc, out, err = run(urls["one"], urls["two"])
        check(rc == 2 and "ECCE is not running: start ECCE first" in err and not out.strip(),
              "no Organizer: 'ECCE is not running', exit 2 (rc=%s %r %r)" % (rc, out, err))
        check(s.state_of(urls["one"]) == "ready" and s.state_of(urls["two"]) == "ready",
              "nothing was launched without an Organizer")

        def annotation(url):
            rc, out = s.driver("meta", url, "annotation")
            return out.strip() if rc == 0 else ""

        check("made by create" in annotation(urls["one"]),
              "create annotation= is stored (%r)" % annotation(urls["one"]))
        #  #742: without a session a local calculation is written through
        #  the data layer.
        annot = os.path.join(build, "ecce-annotate")
        empty2 = tempfile.mkdtemp(prefix="ecce-annotate-nosession-")
        try:
            r_ = subprocess.run([annot, urls["two"], "written offline"],
                                env=s.env({"ECCE_SESSION_ID": "0123456789abcdef",
                                           "ECCE_REALUSERHOME": empty2}),
                                stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                timeout=120)
        finally:
            shutil.rmtree(empty2, ignore_errors=True)
        check(r_.returncode == 0 and b"annotated" in r_.stdout and
              "written offline" in annotation(urls["two"]),
              "ecce-annotate without a session writes the local calculation "
              "(rc=%s %r)" % (r_.returncode, r_.stdout + r_.stderr))

        display = xdisplay.Display().__enter__()
        genv = s.env({"DISPLAY": display.name,
                      "PATH": wrappers + os.pathsep + s.env()["PATH"]})
        olog = os.path.join(s.state, "organizer.log")
        cmds = os.path.join(s.state, "organizer-commands")
        open(cmds, "w").close()
        org = subprocess.Popen(
            [os.path.join(wrappers, "ecce-organizer")],
            env=dict(genv, ECCE_TEST_ORGANIZER=cmds),
            cwd=os.path.join(s.home, "bin"), stdout=open(olog, "w"),
            stderr=subprocess.STDOUT, start_new_session=True)
        import time

        def send(line, timeout=120):
            seen = len(open(olog, errors="replace").read().splitlines())
            with open(cmds, "a") as h:
                h.write(line + "\n")
            want = "ECCE_TEST_ORGANIZER: %s: " % line
            end = time.time() + timeout
            while time.time() < end:
                if org.poll() is not None:
                    return "the Organizer ended (%s)" % org.returncode
                for t in open(olog, errors="replace").read().splitlines()[seen:]:
                    if t.startswith(want):
                        return t[len(want):]
                time.sleep(0.5)
            return "no answer"

        def selected():
            m = re.search(r" selected=(\S+)", send("tree"))
            return m.group(1) if m else None

        #  #781: a launch from the command line leaves the selection alone.
        before = selected()
        check(before is not None, "the tree hook reports the selection (%s)" % before)

        #  The Organizer needs a moment to subscribe: ack arrives, or retry.
        path_one = urls["one"][len("file://"):]
        rc = out = err = None
        end = time.time() + 120
        while time.time() < end:
            rc, out, err = run(path_one, urls["two"], urls["gone"])
            if rc != 2:
                break
            time.sleep(3)
        say(out)
        say(err)
        check(rc == 1, "exit status 1 as one calculation was not launched (%s)" % rc)
        lines = out.splitlines()
        check(any(re.match(r"^one: job id \S+$", l) for l in lines),
              "path argument: 'one: job id N'")
        check(any(re.match(r"^two: job id \S+$", l) for l in lines),
              "URL argument: 'two: job id N'")
        check(any(l.startswith("gone: not launched: not ready") for l in lines),
              "submitted calculation refused with the reason")
        after = selected()
        check(after == before,
              "the Organizer's selection is unchanged (%s -> %s)" % (before, after))
        for name in ("one", "two"):
            st = s.waitState(urls[name], seconds=120,
                             want=harness.FINAL_STATES + ("submitted", "running"))
            check(st not in ("ready", "created", ""), "%s left ready: %s" % (name, st))

        rc, out, err = run(path_one, urls["two"])
        say(out)
        check(rc == 1 and out.count("not launched: not ready") == 2 and
              "job id" not in out,
              "a second call on the launched calculations is refused (rc=%s)" % rc)
        rc, out, err = run(os.path.join(s.state, "decks"))
        check(rc == 1 and "not inside the data folder" in out,
              "a path outside the data folder is refused (rc=%s)" % rc)

        #  #742: through the running Organizer, by path and by URL, with a
        #  line for a path that is no calculation.
        r_ = subprocess.run([annot, path_one, urls["two"], "through the Organizer"],
                            env=s.env(), stdout=subprocess.PIPE,
                            stderr=subprocess.PIPE, timeout=120)
        say(r_.stdout.decode())
        check(r_.returncode == 0 and r_.stdout.decode().count(": annotated") == 2 and
              all("through the Organizer" in annotation(urls[n]) for n in ("one", "two")),
              "ecce-annotate through the Organizer sets both (rc=%s)" % r_.returncode)
        r_ = subprocess.run([annot, os.path.join(s.state, "decks"), "x"],
                            env=s.env(), stdout=subprocess.PIPE,
                            stderr=subprocess.PIPE, timeout=120)
        check(r_.returncode == 1 and b"not annotated" in r_.stdout,
              "a path outside the data folder is refused by ecce-annotate")

        #  #721: a whole study copied in after the tree was read is found.
        study = os.path.join(os.path.dirname(late_dir), "newstudy")
        os.makedirs(study)
        shutil.move(late_hold, os.path.join(study, "late"))
        rc, out, err = run(os.path.join(study, "late"))
        say(out)
        check(re.search(r"^late: job id \S+$", out, re.M) is not None,
              "a calculation in a study copied in later is launched (rc=%s)" % rc)
        check(selected() == before,
              "the selection is unchanged after the re-read launch")

        #  #741: queue and wall time overrides, and what was filled in or dropped.
        for name, extra in (("noq", ("procs=1", "nodes=1", "wall=0 1:0")),
                            ("ovr", ("procs=1", "queue=normal", "nodes=1",
                                     "wall=0 1:0"))):
            url, out = s.create(name, "cp2k_es", deck, "cp2k.cp2kin", rundir,
                                extra=extra)
            if not check(url is not None, "calculation %s created" % name):
                say(out)
                return 1
            urls[name] = url
        rc, out, err = run("on=notl", urls["noq"])
        say(out)
        check("noq: note: no queue stored: using " in out,
              "a launch with no stored queue says which queue it used")
        check("does not pass a time limit: wall time 1:00 h is not applied" in out,
              "a machine without TL says the wall time is dropped")
        rc, out, err = run("on=notl", "queue=debug", "wall=0:20", urls["ovr"])
        say(out)
        rc, ld = s.driver("launchdata", urls["ovr"])
        stored = dict(l.split("=", 1) for l in ld.splitlines() if "=" in l)
        check(stored.get("queue") == "debug", "queue= is stored (%s)" % stored.get("queue"))
        #  #1492: a queue on a machine without a scheduler would start the job
        #  directly on it, on a cluster on the login node.
        with open(os.path.join(s.state, ".ECCE", "MyMachines")) as h:
            row = [l for l in h if l.startswith("notl\t")][0]
        with open(os.path.join(s.state, ".ECCE", "MyMachines"), "a") as h:
            h.write(row.replace("notl", "noqm"))
        rc, out, err = run("on=noqm", "queue=debug", urls["ovr"])
        say(out + err)
        check("knows no scheduler on noqm" in out + err,
              "a queue on a machine without a scheduler is refused")
        rc, ld = s.driver("launchdata", urls["ovr"])
        check("machine=notl" in ld, "the refused request is not stored")
        #  wall= with no queue manager in the way (Shell machine, TL).
        rc, out, err = run("on=localhost", "wall=1:30", urls["ovr"])
        say(out)
        rc, ld = s.driver("launchdata", urls["ovr"])
        stored = dict(l.split("=", 1) for l in ld.splitlines() if "=" in l)
        check(stored.get("wall") == "0 1:30",
              "wall= is stored (%s)" % stored.get("wall"))
        #  #1375: procs= and the machine's default core count.
        def stored_of(url):
            rc, ld = s.driver("launchdata", url)
            return dict(l.split("=", 1) for l in ld.splitlines() if "=" in l)

        for name in ("zero", "zero2", "swap"):
            url, out = s.create(name, "cp2k_es", deck, "cp2k.cp2kin", rundir,
                                extra=("procs=%d" % (1 if name == "swap" else 0),
                                       "queue=normal", "nodes=1", "wall=0 1:0"))
            if not check(url is not None, "calculation %s created" % name):
                say(out)
                return 1
            urls[name] = url
        rc, out, err = run(urls["zero"])
        say(out)
        check("zero: not launched: no core count stored" in out,
              "no machine given and no core count stored: refused")
        rc, out, err = run("on=dflt", "queue=normal", "procs=99", urls["zero"])
        say(out)
        check("zero: not launched: procs=99 is outside the limits" in out,
              "procs= above the queue limit is refused with the reason")
        check(s.state_of(urls["zero"]) == "ready",
              "the refused calculation was not submitted")
        rc, out, err = run("on=dflt", "queue=normal", urls["zero"])
        say(out)
        check("zero: note: no core count stored: using 4, the machine's default" in out,
              "on= fills the machine's default core count and says so")
        check(stored_of(urls["zero"]).get("procs") == "4",
              "the default core count is stored (%s)" % stored_of(urls["zero"]).get("procs"))
        rc, out, err = run("on=localhost", "procs=2", urls["zero2"])
        say(out)
        check(stored_of(urls["zero2"]).get("procs") == "2",
              "procs= is stored (%s)" % stored_of(urls["zero2"]).get("procs"))
        rc, out, err = run("on=dflt", "queue=normal", "procs=3", urls["swap"])
        say(out)
        check("swap: note: cores 1" in out and stored_of(urls["swap"]).get("procs") == "3",
              "procs= replacing a stored value says so")
        #  #1449: a stored node count of 0 is unset: launched with 1, and said so.
        url, out = s.create("nonodes", "cp2k_es", deck, "cp2k.cp2kin", rundir,
                            extra=("procs=2", "queue=normal", "nodes=0", "wall=0 1:0"))
        if not check(url is not None, "calculation nonodes created"):
            say(out)
            return 1
        rc, out, err = run("on=localhost", url)
        say(out)
        check("nonodes: note: no node count stored: using 1" in out,
              "a stored node count of 0 is filled with 1 and says so")
        check(stored_of(url).get("nodes") == "1",
              "the node count is stored as 1 (%s)" % stored_of(url).get("nodes"))
        #  #1464: a stored GPU request is checked against the queue it is sent
        #  to, not only a gpus= given now.
        url, out = s.create("gpu4", "cp2k_es", deck, "cp2k.cp2kin", rundir,
                            extra=("procs=2", "queue=normal", "nodes=1", "wall=0 1:0"))
        if not check(url is not None, "calculation gpu4 created"):
            say(out)
            return 1
        rc, out, err = run("on=dflt", "queue=normal", "gpus=4", url)
        say(out)
        check(stored_of(url).get("gpus") == "4", "gpus=4 is stored on queue normal (%s)"
              % stored_of(url).get("gpus"))
        rc, out, err = run("on=dflt", "queue=debug", url)
        say(out)
        check("gpu4: not launched: stored GPUs 4 is more than queue debug allows (1)" in out,
              "a stored 4 GPUs moved to a 1-GPU queue is refused")
        rc, out, err = run("procs=0", urls["swap"])
        check(rc == 64 and "procs= needs" in err, "procs=0 is a usage error (rc=%s)" % rc)

        #  A launch replaces the machine settings the open Machine Browser's
        #  list points to; its 5 s timer read them after that (#1491).
        send("start MachineBrowser")
        check("MachineBrowser=1" in send("inprocess"), "the Machine Browser is open")
        mach = os.path.join(s.state, ".ECCE", "MyMachines")
        with open(mach) as h:
            row = h.read().splitlines()[0].split("\t")
        with open(mach, "a") as h:
            h.write("\t".join(["later", "later.invalid"] + row[2:]) + "\n")
        listed = False
        for n in range(3):
            rc, out, err = run(urls["one"])
            say("launch %d: rc=%s %s" % (n + 1, rc, out.strip()[:120]))
            time.sleep(12)
            answer = send("inprocess")
            if not check("MachineBrowser=1" in answer,
                         "launch %d with the Machine Browser open: ECCE goes on (%s)"
                         % (n + 1, answer[:60])):
                break
        names = [l for l in open(olog, errors="replace").read().splitlines()
                 if l.startswith("[MACHBROWSER] list:")]
        check(bool(names) and " later" in names[-1],
              "the list shows a machine added to the files after a launch (%s)"
              % (names[-1:] or "no list"))
    finally:
        if org and org.poll() is None:
            os.killpg(org.pid, signal.SIGTERM)  # gdb and the Organizer too
        if org and (failures or args.gdb):
            say(open(olog, errors="replace").read()[-6000:])
        if display:
            display.__exit__(None, None, None)
        left = s.stop()
        if left:
            failures.append("processes left running: %r" % left)

    if failures:
        say("FAILED (%d): %s" % (len(failures), "; ".join(failures)))
        return 1
    say("PASSED")
    return 0


if __name__ == "__main__":
    sys.exit(main())
