#!/usr/bin/env python3
"""ecce-remote: put files into a calculation's run directory and run commands
there, through the running Organizer, on the local machine.

Checks: put stores a file; a second put and a path with '..' or through a
symbolic link are refused; --force replaces; run gives output, error output
and the exit code back unchanged (spaces, quotes, non-ASCII), stops at the
time limit with 124; every request is in the run log.

    tests/launch/ecce_remote_test.py [--build DIR] [--keep]

Exit status 77 (CTest SKIP) without Xvfb or the built binaries.
"""

import argparse
import os
import re
import shutil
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
    import time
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
    exe = os.path.join(build, "ecce-remote")
    if not os.access(exe, os.X_OK):
        say("FAIL: ecce-remote is not built in %s" % build)
        return 1
    import xdisplay

    s = harness.Session(build, "ecce-remote", {"CP2K": "/bin/true"},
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
    s.registerMachine("localhost", "Shell", {"CP2K": "/bin/true"})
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
        url, out = s.create("fin", "cp2k_es", deck, "cp2k.cp2kin", rundir,
                            extra=("procs=1", "queue=normal", "nodes=1",
                                   "wall=0 1:0"))
        if not check(url is not None, "calculation created"):
            say(out)
            return 1
        rc, out = s.launch(url)
        check(rc == 0, "launched")
        st = s.waitState(url, seconds=240)
        check(st in ("completed", "failed", "unsuccessful"),
              "the job has finished (%s)" % st)

        #  The run directory is the folder that holds the deck's copy.
        hits = []
        for root, dirs, files in os.walk(rundir):
            if "cp2k.cp2kin" in files:
                hits.append(root)
        if not check(len(hits) == 1, "one run directory found (%r)" % hits):
            return 1
        outputs = os.path.join(url[len("file://"):], "Outputs")
        run_dir = hits[0]

        def run(*argv, **kw):
            r = subprocess.run([exe] + list(argv), env=s.env(kw.get("env")),
                               stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                               timeout=300)
            return r.returncode, r.stdout, r.stderr

        rc, out, err = run()
        check(rc == 64, "no argument: usage, exit 64 (rc=%s)" % rc)
        rc, out, err = run("run", url)
        check(rc == 64, "run without a command: usage (rc=%s)" % rc)

        display = xdisplay.Display().__enter__()
        genv = s.env({"DISPLAY": display.name,
                      "PATH": wrappers + os.pathsep + s.env()["PATH"]})
        org = subprocess.Popen(
            [os.path.join(wrappers, "ecce-organizer")], env=genv,
            cwd=os.path.join(s.home, "bin"),
            stdout=open(os.path.join(s.state, "organizer.log"), "w"),
            stderr=subprocess.STDOUT, start_new_session=True)
        end = time.time() + 120
        while time.time() < end:
            rc, out, err = run("run", url, "--", "true")
            if rc != 2:
                break
            time.sleep(3)
        check(rc == 0, "run true: exit 0 (rc=%s %r)" % (rc, err))

        local = os.path.join(work, "data file.txt")
        open(local, "w").write("hello\n")
        rc, out, err = run("put", url, local)
        check(rc == 0 and b"put (6 bytes)" in out, "put stores the file (rc=%s %r)" % (rc, err))
        check(open(os.path.join(run_dir, "data file.txt")).read() == "hello\n",
              "the file is in the run directory, name with a space")
        open(local, "w").write("second\n")
        rc, out, err = run("put", url, local)
        check(rc == 65 and b"exists" in err, "no overwrite without --force (rc=%s)" % rc)
        check(open(os.path.join(run_dir, "data file.txt")).read() == "hello\n",
              "the file is unchanged after the refusal")
        rc, out, err = run("put", "--force", url, local)
        check(rc == 0 and open(os.path.join(run_dir, "data file.txt")).read() == "second\n",
              "--force replaces the file (rc=%s)" % rc)
        rc, out, err = run("put", "--to", "../x", url, local)
        check(rc == 65 and b"leaves" in err, "--to with '..' is refused (rc=%s %r)" % (rc, err))
        rc, out, err = run("put", "--to", "/tmp", url, local)
        check(rc == 65, "--to with an absolute path is refused (rc=%s)" % rc)

        outside = tempfile.mkdtemp(prefix="ecce-remote-outside-")
        try:
            os.symlink(outside, os.path.join(run_dir, "link"))
            os.symlink(os.path.join(outside, "t"), os.path.join(run_dir, "flink"))
            rc, out, err = run("put", "--to", "link", url, local)
            check(rc == 65 and not os.listdir(outside),
                  "a folder link out of the run directory is refused (rc=%s)" % rc)
            rc, out, err = run("put", "--force", url, os.path.join(work, "data file.txt"))
            os.rename(os.path.join(run_dir, "data file.txt"), os.path.join(run_dir, "gone"))
            shutil.copy(local, os.path.join(work, "flink"))
            rc, out, err = run("put", "--force", url, os.path.join(work, "flink"))
            check(rc == 65 and b"symbolic link" in err and not os.listdir(outside),
                  "a file link is refused even with --force (rc=%s)" % rc)
        finally:
            shutil.rmtree(outside, ignore_errors=True)

        rc, out, err = run("run", url, "--", "printf", "'%s\\n'", "\"a b\"", "'q'", "\u00e5\u00e4\u00f6")
        check(rc == 0 and out == "a b\nq\n\u00e5\u00e4\u00f6\n".encode("utf-8"),
              "quotes, spaces and non-ASCII reach the command (%r)" % out)
        rc, out, err = run("run", url, "--", "echo out; echo err >&2; exit 7")
        check(rc == 7 and out == b"out\n" and err == b"err\n",
              "output, error output and exit code come back apart (rc=%s %r %r)" % (rc, out, err))
        rc, out, err = run("run", url, "--", "pwd")
        check(out.decode().strip().endswith(os.path.basename(run_dir)),
              "the command runs in the run directory (%r)" % out)
        rc, out, err = run("run", "--timeout", "2", url, "--", "sleep 30")
        check(rc == 124, "the time limit stops it, exit 124 (rc=%s)" % rc)

        runlog = ""
        for name in os.listdir(outputs):
            if name.endswith(".ecce_run_log"):
                runlog = open(os.path.join(outputs, name), errors="replace").read()
        check("ecce-remote" in runlog and "exit 7" in runlog and "refused" in runlog,
              "requests and refusals are in the run log")

        #  The same on a registered machine (#1002), and through the two names.
        mdir = os.path.join(s.state, "mach put")
        os.makedirs(mdir)
        open(local, "w").write("m1\n")
        rc, out, err = run("put", "--machine", "localhost", local, mdir)
        check(rc == 0 and open(os.path.join(mdir, "data file.txt")).read() == "m1\n",
              "machine put stores the file (rc=%s %r)" % (rc, err))
        open(local, "w").write("m2\n")
        rc, out, err = run("put", "--machine", "localhost", local, mdir)
        check(rc == 65 and b"exists" in err and
              open(os.path.join(mdir, "data file.txt")).read() == "m1\n",
              "machine put: no overwrite without --force (rc=%s)" % rc)
        rc, out, err = run("put", "--force", "--machine", "localhost", local, mdir)
        check(rc == 0 and open(os.path.join(mdir, "data file.txt")).read() == "m2\n",
              "machine put: --force replaces (rc=%s)" % rc)
        #  The answer about a target is one line; "report<newline>new" was
        #  checked as that name and then written over "report".
        old, odd = os.path.join(mdir, "report"), os.path.join(work, "report\nnew")
        open(old, "w").write("keep\n")
        open(odd, "w").write("other\n")
        rc, out, err = run("put", "--machine", "localhost", odd, mdir)
        check(rc == 65 and b"line break" in err and open(old).read() == "keep\n" and
              not os.path.exists(os.path.join(mdir, "report\nnew")),
              "a file name with a line break is refused, nothing replaced (rc=%s %r)" % (rc, err))
        r = subprocess.run([os.path.join(build, "launchjob"), "cancelremote", "localhost"],
                           env=s.env(), stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=120)
        check(r.returncode == 0 and r.stdout.startswith(b"cancelled lines=1,1"),
              "after a cancel the work ends by itself (rc=%s %r)" % (r.returncode, r.stdout))
        newdir = os.path.join(s.state, "made", "deeper")
        rc, out, err = run("put", "--machine", "localhost", local, newdir)
        check(rc == 65 and b"--mkdir" in err and not os.path.exists(newdir),
              "machine put: a missing directory is refused (rc=%s %r)" % (rc, err))
        rc, out, err = run("put", "--mkdir", "--machine", "localhost", local, newdir)
        check(rc == 0 and os.path.isfile(os.path.join(newdir, "data file.txt")),
              "machine put: --mkdir makes it (rc=%s %r)" % (rc, err))
        rc, out, err = run("put", "--machine", "nosuchmachine", local, mdir)
        check(rc == 65 and b"not a machine registered" in err,
              "an unregistered machine is refused (rc=%s %r)" % (rc, err))
        rc, out, err = run("run", "--machine", "localhost", "--", "echo out; echo err >&2; exit 5")
        check(rc == 5 and out == b"out\n" and err == b"err\n",
              "machine run: output, error and exit code come back (rc=%s %r %r)" % (rc, out, err))
        rc, out, err = run("run", "--machine", "localhost", "--timeout", "2", "--", "sleep 30")
        check(rc == 124, "machine run: the time limit, exit 124 (rc=%s)" % rc)
        rc, out, err = run("run", "--machine", "nosuchmachine", "--", "true")
        check(rc == 65, "machine run on an unregistered machine is refused (rc=%s)" % rc)
        rc, out, err = run("put", "--machine", "localhost", local)
        check(rc == 64, "machine put without a directory: usage (rc=%s)" % rc)
        for name, argv in (("ecce-machine-put", ["--force", "localhost", local, mdir]),
                           ("ecce-machine-run", ["localhost", "echo", "alias"])):
            alias = os.path.join(build, name)
            if not os.access(alias, os.X_OK):
                check(False, "%s is built" % name)
                continue
            r = subprocess.run([alias] + argv, env=s.env(), stdout=subprocess.PIPE,
                               stderr=subprocess.PIPE, timeout=300)
            check(r.returncode == 0 and (name.endswith("put") or r.stdout == b"alias\n"),
                  "%s works (rc=%s %r)" % (name, r.returncode, r.stderr))
        home = s.env().get("ECCE_REALUSERHOME", s.env()["HOME"])
        try:
            mlog = open(os.path.join(home, ".ECCE", "machine_remote.log"), errors="replace").read()
        except OSError:
            mlog = ""
        check("machine localhost" in mlog and "exit 5" in mlog and "refused" in mlog,
              "machine uses and refusals are in ~/.ECCE/machine_remote.log")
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
