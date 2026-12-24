#!/usr/bin/env python3
"""Register Machines, Codes tab: the "Test job" button (#857).

A stand-in NWChem prints a stored output (or, in the failing run, a cut one
that ends in an error line). Register Machines runs headless under Xvfb with
its test hook (ECCE_MACHREG_SCRIPT: select the machine, choose the code,
`click code:test`) against an isolated session with the Organizer running;
the test follows the line "[MACHREG] testjob: ..." the window prints.
Three endings: finished, failed (with the last lines), no running session.
A second test finds the first one's copy already in Machine_tests.

    tests/launch/machregister_testjob_test.py [--build DIR] [--keep]

Exit status 77 (CTest SKIP) without Xvfb or the built binaries.
"""

import argparse
import os
import shutil
import subprocess
import sys
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tests", "apps"))

import harness  # noqa: E402
from harness import say  # noqa: E402

failures = []
MARK = "[MACHREG] testjob: "
LAST = "ECCE-TEST-LAST-LINE: the input is wrong"


def check(ok, what):
    say("  %s %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        failures.append(what)
    return ok


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", help="the build tree (default: $ECCE_TEST_BUILD, else build-cmake)")
    ap.add_argument("--keep", action="store_true")
    args = ap.parse_args()
    build = harness.buildtree.find(args.build)

    if not shutil.which("Xvfb"):
        harness.skip("Xvfb is not installed")
    harness.prerequisites(build, ())
    for exe in ("organizer", "machregister"):
        if not os.access(harness.buildtree.exe(os.path.join(build, exe)), os.X_OK):
            harness.buildtree.missing("%s is not built in %s" % (exe, build))
    for tool in ("ecce-mkdir", "ecce-copy", "ecce-rerun", "ecce-move"):
        if not os.access(os.path.join(build, tool), os.X_OK):
            say("FAIL: %s is not built" % tool)
            return 1
    import xdisplay

    fixture = os.path.join(REPO, "tests", "apps", "fixtures", "calc-water-opt")
    stored = os.path.join(fixture, "Outputs", "nwch.nwout")
    s = harness.Session(build, "machregister-testjob", {"NWChem": "/bin/true"},
                        local=True, keep=args.keep)
    mode = os.path.join(s.state, "standin-mode")
    open(mode, "w").write("ok\n")
    standin = os.path.join(s.state, "standin-nwchem")
    with open(standin, "w") as h:
        # The output goes where NWChem's would: stdout and the files ECCE reads.
        h.write("""#!/bin/sh
if [ "$(cat '%(mode)s')" = fail ]; then
  { head -n 30 '%(stored)s'; echo '%(last)s'; } | tee ecce.out nwch.out
  exit 1
fi
[ "$(cat '%(mode)s')" = slow ] && sleep 40
cat '%(stored)s' | tee ecce.out nwch.out
exit 0
""" % {"mode": mode, "stored": stored, "last": LAST})
    os.chmod(standin, 0o755)

    for name in ("organizer", "machregister"):
        harness.link(os.path.join(build, name), os.path.join(s.home, "bin", name))
    for tool in ("ecce-mkdir", "ecce-copy", "ecce-rerun", "ecce-move"):
        harness.link(os.path.join(build, tool), os.path.join(s.home, "bin", tool))
    gw = os.path.join(REPO, "packaging", "gateway")
    for name in os.listdir(gw):
        if name.startswith("ecce-"):
            harness.link(os.path.join(gw, name), os.path.join(s.home, "bin", name))
    wrappers = os.path.join(s.state, "wrappers")
    shutil.rmtree(wrappers, ignore_errors=True)
    shutil.copytree(os.path.join(build, "wrappers"), wrappers)
    for entry in os.listdir(wrappers):
        os.chmod(os.path.join(wrappers, entry), 0o755)

    rundir = os.path.join(s.state, "run")
    os.makedirs(rundir, exist_ok=True)
    s.registerMachine("localhost", "Shell", {"NWChem": standin})
    with open(os.path.join(s.state, ".ECCE", "MachPrefs"), "w") as h:
        h.write("localhost:\t%s|ssh|normal|%s|%s||1|1|60|0|0|1\n"
                % (s.user(), rundir, rundir))
    deck = os.path.join(fixture, "Inputs", "nwch.nw")
    home = os.path.join(s.localData(), "users", "local")
    example = os.path.join(home, "Examples", "Getting_Started", "methane")
    machine_dir = os.path.join(home, "Machine_tests", "NWChem_on_localhost")

    display = org = None
    try:
        if not s.services(True):
            check(False, "services came up")
            return 1

        # The stored example, made as the other launch tests make theirs; the
        # Organizer's own import of the example sets may have made it already.
        url, out = s.create("methane", "nwchem_es", deck, "nwch.nw", rundir)
        if not check(url is not None, "created the example calculation"):
            say(out)
            return 1
        path = url[len("file://"):]
        shutil.rmtree(path)
        shutil.copytree(fixture, path)
        rc, out = s.driver("mdsetup", url, "localhost", rundir, s.user(),
                           "queue=normal", "procs=1", "nodes=1", "wall=0 1:0")
        check(rc == 0, "launch settings stored for the example")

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

        check("selected=" in send("tree"), "the Organizer is up")

        def tool(name, *argv):
            end = time.time() + 120
            while True:
                r = subprocess.run([os.path.join(build, name)] + list(argv),
                                   env=s.env(), stdout=subprocess.PIPE,
                                   stderr=subprocess.STDOUT, timeout=300)
                out = r.stdout.decode("utf-8", "replace")
                if r.returncode != 2 or time.time() > end:
                    return r.returncode, out
                time.sleep(3)

        if not os.path.isdir(example):
            folder = os.path.dirname(example)
            rc, out = tool("ecce-mkdir", "-p", folder)
            check(rc == 0, "folder Examples/Getting_Started made (%s)" % out.strip())
            rc, out = tool("ecce-move", path, folder)
            check(rc == 0 and os.path.isdir(example),
                  "the example is at Examples/Getting_Started/methane (%s)" % out.strip())
        else:
            say("  the Organizer had imported Examples/Getting_Started/methane; used as is")

        script = os.path.join(s.state, "machreg-script")
        open(script, "w").write("select localhost\ntab codes\ncode NWChem\n"
                                "click code:test\nwait 170000\nquit\n")

        def test_job(extra=None):
            """Run Register Machines until it prints the test's ending."""
            env = s.env(dict({"DISPLAY": display.name,
                              "ECCE_MACHREG_SCRIPT": script}, **(extra or {})))
            p = subprocess.Popen([os.path.join(build, "machregister")], env=env,
                                 cwd=s.state, stdout=subprocess.PIPE,
                                 stderr=subprocess.STDOUT, text=True,
                                 start_new_session=True)
            found, lines = [], []

            def reader():
                for l in p.stdout:
                    lines.append(l)
                    if MARK in l:
                        found.append(l.split(MARK, 1)[1].strip())
                        return
            t = threading.Thread(target=reader, daemon=True)
            t.start()
            t.join(180)
            if p.poll() is None:
                p.terminate()
                try:
                    p.wait(20)
                except subprocess.TimeoutExpired:
                    p.kill()
            if not found:
                say("".join(lines)[-1500:])
            return found[0] if found else None

        open(mode, "w").write("ok\n")
        text = test_job()
        say("  " + str(text))
        check(text == "The test job of NWChem on localhost finished.",
              "finished: the sentence says so")
        check(os.path.isdir(os.path.join(machine_dir, "methane")) and
              os.path.isdir(os.path.join(machine_dir, "methane_r2")),
              "the project Machine_tests/NWChem_on_localhost holds the copy and its rerun")

        open(mode, "w").write("fail\n")
        text = test_job()
        say("  " + str(text))
        check(text is not None and
              text.startswith("The test job of NWChem on localhost failed: ") and
              LAST in text,
              "failed: the sentence names the output's last lines")
        check(os.path.isdir(os.path.join(machine_dir, "methane_r3")),
              "the second test found the copy there and reran it")

        #  Longer than the wait for a queue: a running job is not "waiting".
        open(mode, "w").write("slow\n")
        text = test_job({"ECCE_TEST_QUEUE_WAIT": "15"})
        say("  " + str(text))
        check(text == "The test job of NWChem on localhost finished.",
              "a job that runs longer than the queue wait is followed to its end")

        text = test_job({"ECCE_SESSION_ID": "0123456789abcdef"})
        say("  " + str(text))
        check(text is not None and text.startswith("ECCE is not running"),
              "no running session: the sentence says to start ECCE")
    finally:
        if org is not None and org.poll() is None:
            org.terminate()
        if display is not None:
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
