#!/usr/bin/env python3
"""A Reconnect that cannot fetch the results again keeps the stored ones.

A stand-in writes an output and fails, so the calculation is Incomplete and
may be reconnected. A cube file that lay in the folder before is not stored
as this job's. Then the main output is removed from the run folder, and
after that the whole folder, as a cluster's clean-up of scratch does. Each
Reconnect must say what is gone and leave the stored output and the state as
they were. With the folder back, a Reconnect works.

    tests/launch/reconnect_keeps_results_test.py [--build DIR] [--keep]

Exit status 77 (CTest SKIP) without Xvfb or the built binaries.
"""

import argparse
import os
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
    args = ap.parse_args()
    build = harness.buildtree.find(args.build)
    if not shutil.which("Xvfb"):
        harness.skip("Xvfb is not installed")
    harness.prerequisites(build, ())
    if not os.access(harness.buildtree.exe(os.path.join(build, "organizer")), os.X_OK):
        harness.buildtree.missing("organizer is not built in %s" % build)
    import sessionkey
    import xdisplay

    s = harness.Session(build, "reconnect-keeps", {"CP2K": "/bin/true"},
                        local=True, keep=args.keep)
    code = os.path.join(s.state, "failing-cp2k")
    with open(code, "w") as h:
        h.write("#!/bin/sh\necho 'the only copy of this line'\n"
                "echo new > same.cube\necho new > new.cube\nexit 1\n")
    os.chmod(code, 0o755)
    harness.link(os.path.join(build, "organizer"),
                 os.path.join(s.home, "bin", "organizer"))
    wrappers = os.path.join(s.state, "wrappers")
    shutil.rmtree(wrappers, ignore_errors=True)
    shutil.copytree(os.path.join(build, "wrappers"), wrappers)
    for entry in os.listdir(wrappers):
        os.chmod(os.path.join(wrappers, entry), 0o755)
    s.registerMachine("localhost", "Shell", {"CP2K": code})
    work = os.path.join(s.state, "decks")
    jobs = os.path.join(s.state, "run")
    os.makedirs(work, exist_ok=True)
    os.makedirs(jobs, exist_ok=True)
    deck = os.path.join(work, "a.cp2kin")
    with open(deck, "w") as h:
        h.write("&GLOBAL\n  RUN_TYPE ENERGY\n&END GLOBAL\n")

    display = org = None
    try:
        if not check(s.services(True), "services came up"):
            return 1
        url, out = s.create("kept", "cp2k_es", deck, "cp2k.cp2kin", jobs,
                            extra=("procs=1", "queue=normal", "nodes=1",
                                   "wall=0 1:0"))
        if not check(url is not None, "calculation created"):
            say(out)
            return 1
        # What an earlier calculation left in the folder.
        prior = os.path.join(jobs, "kept-project", "kept")
        os.makedirs(prior, exist_ok=True)
        for name in ("old.cube", "same.cube"):
            with open(os.path.join(prior, name), "w") as h:
                h.write("old\n")
        time.sleep(1)
        rc, out = s.launch(url)
        check(rc == 0, "launched")
        ran = [l.split(":", 1)[1].strip() for l in out.splitlines()
               if l.startswith("run directory:")]
        rundir = ran[-1] if ran else ""
        before = s.waitState(url, seconds=180)
        check(before in ("unsuccessful", "incomplete"),
              "the failed job is Incomplete (%s)" % before)
        outputs = os.path.join(url[len("file://"):], "Outputs")

        def stored():
            for name in os.listdir(outputs) if os.path.isdir(outputs) else ():
                try:
                    with open(os.path.join(outputs, name), errors="replace") as h:
                        if "the only copy" in h.read():
                            return name
                except OSError:
                    pass
            return ""

        for _ in range(60):
            if stored():
                break
            time.sleep(1)
        main_out = stored()
        if not check(main_out != "", "its output is stored (%s)" % main_out):
            return 1

        def cubes():
            return sorted(n for n in os.listdir(outputs) if n.endswith(".cube"))

        check(os.path.realpath(rundir) == os.path.realpath(prior),
              "ran in the folder that was there (%s)" % rundir)
        for _ in range(30):
            if "new.cube" in cubes():
                break
            time.sleep(1)
        check(cubes() == ["new.cube", "old.cube", "same.cube"],
              "every cube file is stored (%s)" % cubes())
        why = s.reason_of(url) or ""
        check("old.cube was in the folder before this run and may be old" in why,
              "the note names the one the job left alone (%s)" % why)

        display = xdisplay.Display().__enter__()
        genv = s.env({"DISPLAY": display.name,
                      "PATH": wrappers + os.pathsep + s.env()["PATH"]})
        with open(os.path.join(s.state, ".ECCE", "waiting", "session"), "w") as h:
            h.write(sessionkey.key(genv.get("ECCE_SESSION_ID", ""), genv) + "\n")
        cmds = os.path.join(s.state, "organizer-commands")
        open(cmds, "w").close()
        olog = os.path.join(s.state, "organizer.log")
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

        def refused(what, words):
            ans = send("reconnectselected %s" % url)
            say("  %s: %s" % (what, ans))
            check(words in ans and "kept" in ans, "%s: said so" % what)
            check(stored() == main_out, "%s: the stored output is still there" % what)
            now = s.state_of(url)
            check(now == before, "%s: the state is as before (%s)" % (what, now))

        away = rundir + ".away"
        os.rename(os.path.join(rundir, main_out), os.path.join(jobs, "out.away"))
        refused("output gone", "no longer has " + main_out)
        os.rename(os.path.join(jobs, "out.away"), os.path.join(rundir, main_out))
        os.rename(rundir, away)
        refused("run folder gone", "is not there")

        os.rename(away, rundir)
        mark = os.path.join(rundir, ".ecce.job")
        own = open(mark).read() if os.path.exists(mark) else ""
        check(own.strip() != "", "the run folder tells whose files it holds")
        with open(mark, "w") as h:
            h.write("999999999\n")
        refused("another job ran there", "another job")
        os.remove(mark)
        ans = send("reconnectselected %s" % url)
        say("  back: %s" % ans)
        check("kept: reconnected" in ans, "folder back: the Reconnect works")
        end = s.waitState(url, seconds=180)
        check(end == before, "ended as before (%s)" % end)
        for _ in range(60):
            if stored():
                break
            time.sleep(1)
        check(stored() == main_out, "the output was fetched again")
        check("can't tell" in ans, "a folder without the note: said so")
        check(not os.path.exists(mark), "and no note is made up for it")
    finally:
        if org and org.poll() is None:
            org.terminate()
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
