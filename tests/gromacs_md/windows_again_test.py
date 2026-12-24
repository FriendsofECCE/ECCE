#!/usr/bin/env python3
"""A job of all umbrella windows that is run again (#1506): the finished
windows stay, the others go on, and only a whole run counts as finished.
The real job script with a stand-in for gmx, a few seconds; windows_job_test.py
does the same with GROMACS itself."""
import os
import shutil
import subprocess
import sys
import tempfile

import windows_script as ws
from run_tests import check, REPO, Home
import run_tests as rt

RESULTS = ("topol.tpr", "pullf.xvg", "pullx.xvg", "confout.gro", "md.log")
EQ, PROD = 100, 1000


def deck(d, prod=PROD, broken=()):
    """Four windows packed by ecce-umbrella."""
    os.makedirs(d, exist_ok=True)
    args = [sys.executable, os.path.join(REPO, "scripts", "ecce_umbrella.py"), "--json", "pack",
            "--out", os.path.join(d, "gromacs.gmxwin"), "--archive", os.path.join(d, "window_starts.gmxtgz")]
    for name, steps in (("eq", EQ), ("prod", prod)):
        path = os.path.join(d, name + ".in")
        with open(path, "w") as h:
            h.write("integrator = md\ndt = 0.002\nnsteps = %d\npull-coord1-init = 0.3\n" % steps)
        args += ["--" + name, path]
    for n in range(1, 5):
        path = os.path.join(d, "start%d.gro" % n)
        with open(path, "w") as h:
            h.write("window %d %s\n" % (n, "BROKEN" if n in broken else ""))
        args.append("%d:%g:%s" % (n, 0.2 + 0.1 * n, path))
    p = subprocess.run(args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    check(p.returncode == 0, "packed" if p.returncode == 0 else p.stdout.decode()[-500:])
    with open(os.path.join(d, "topol.top"), "w") as h:
        h.write("[ system ]\n")


def mode(d, text):
    with open(os.path.join(d, "fake.mode"), "w") as h:
        h.write(text)


def steps(d):
    """What the stand-in has run since the last call."""
    path = os.path.join(d, "fake.steps")
    out = []
    if os.path.exists(path):
        with open(path) as h:
            out = [l.split() for l in h]
        os.remove(path)
    return [(w, part, int(a), int(b)) for w, part, a, b in out]


def stamp(d, n):
    out = []
    for f in RESULTS:
        path = os.path.join(d, "w%02d_%s" % (n, f))
        with open(path, "rb") as h:
            out.append((os.stat(path).st_mtime_ns, h.read()))
    return out


def text(d):
    with open(os.path.join(d, "gromacs.gmxlog")) as h:
        return h.read()


def main():
    rt.verbose = True
    base = os.path.expanduser("~/.cache")
    os.makedirs(base, exist_ok=True)
    tmp = tempfile.mkdtemp(prefix="windows-again-", dir=base)
    try:
        home = Home(tmp, ws.fakeGmx(tmp))

        def job(name, **more):
            d = os.path.join(tmp, name)
            deck(d, **more)
            return d, ws.Job(home, d)

        def state(j):
            return [r[2] for r in j.rows()]

        full = [(p, a, b) for p, a, b in (("eq", 0, EQ), ("prod", 0, PROD))]

        print("== killed in window 2 and run again")
        d, j = job("again")
        mode(d, "w02 prod hang\n")
        j.start()
        check(j.until("ECCE-WINDOW 2 .* running production") and j.until("ECCE-WINDOW 1 .* done"), "window 2 runs")
        ws.time.sleep(0.5)
        j.stop(ws.signal.SIGKILL)
        check(state(j) == ["done", "running", "waiting", "waiting"], "left behind: %s" % state(j))
        kept = stamp(d, 1)
        steps(d)
        mode(d, "")
        check(j.run() == "0", "the second job finished all: %s" % j.status())
        check(state(j) == ["done"] * 4, "every window is done: %s" % state(j))
        check(stamp(d, 1) == kept, "window 1 was not touched")
        ran = steps(d)
        check(ran == [("w02", "prod", PROD // 2, PROD)] +
              [("w%02d" % n,) + x for n in (3, 4) for x in full], "only the missing steps ran: %s" % ran)
        check("1 of 4 windows were finished before" in text(d), "the output says what was kept")

        print("== run once more with everything finished")
        all4 = [stamp(d, n) for n in range(1, 5)]
        check(j.run() == "0" and not steps(d) and all4 == [stamp(d, n) for n in range(1, 5)], "nothing ran")

        print("== as after Reset for Rerun: the files beside the folders are gone")
        for f in ws.glob.glob(os.path.join(d, "w0[0-9]_*")):
            os.remove(f)
        check(j.run() == "0" and not steps(d) and [stamp(d, n)[0][1] for n in range(1, 5)] ==
              [a[0][1] for a in all4], "laid out again, nothing ran")

        print("== the folder was emptied, ECCE holds windows 1 and 3")
        keys = [r[6][len("key="):] for r in j.rows()]
        for f in ws.glob.glob(os.path.join(d, "w0*")):
            shutil.rmtree(f) if os.path.isdir(f) else os.remove(f)
        with open(os.path.join(d, "ecce-windows.have"), "w") as h:
            h.write("# finished windows that ECCE holds: number and input\n1 %s\n3 %s\n4 1-2\n" % (keys[0], keys[2]))
        check(j.run() == "0" and state(j) == ["done"] * 4, "all done: %s" % state(j))
        ran = steps(d)
        check([x[0] for x in ran] == ["w02", "w02", "w04", "w04"], "only 2 and 4 ran: %s" % ran)

        print("== other settings")
        os.remove(os.path.join(d, "ecce-windows.have"))
        deck(d, prod=2 * PROD)
        check(j.run() == "0" and len(steps(d)) == 8, "every window ran again")
        check("not the one of the last run" in text(d), "and the output says why")

        print("== parts that did not end well")
        for what, phase, why in (("prod term", "production", "before the last step"),
                                 ("prod code", "production", "exit status 1"),
                                 ("prod empty", "production", "no pull data"),
                                 ("eq term", "equilibration", "before the last step"),
                                 ("eq code", "equilibration", "exit status 1")):
            d, j = job("bad-" + what.replace(" ", "-"))
            mode(d, "w02 %s\n" % what)
            check(j.run() == "231", "%s: the job is not complete (%s)" % (what, j.status()))
            row = j.rows()[1]
            check(state(j) == ["done", "failed", "done", "done"] and row[3] == phase and why in " ".join(row),
                  "%s: window 2 is %s" % (what, " ".join(row)))
            check(not ws.glob.glob(os.path.join(d, "w02_*")), "none of its files is given as a result")
            if phase == "equilibration":
                check(("w02", "prod") not in [x[:2] for x in steps(d)], "and no production followed")

        print("== a checkpoint that mdrun refuses")
        d, j = job("refuse")
        mode(d, "w02 prod hang\n")
        j.start()
        j.until("ECCE-WINDOW 2 .* running production")
        ws.time.sleep(0.5)
        j.stop()
        check(j.status() == "302", "told to stop: %s" % j.status())
        steps(d)
        mode(d, "w02 prod refuse\n")
        check(j.run() == "0", "the second job finished: %s" % j.status())
        ran = steps(d)
        check(ran[0] == ("w02", "prod", 0, PROD), "that part starts again, the equilibration does not: %s" % ran[:2])

        print("== an extra .mdp line that holds every window at one distance")
        for extra in ("pull-coord1-init = 0.5", "pull_coord1-init=0.3 ; again", "PULL-COORD1_INIT ="):
            path = os.path.join(tmp, "extra.mdp")
            with open(path, "w") as h:
                h.write("integrator = md\npull-coord1-init = 0.3\n%s\n" % extra)
            p = subprocess.run([sys.executable, os.path.join(REPO, "scripts", "ecce_umbrella.py"), "--json", "pack",
                                "--out", os.path.join(tmp, "x"), "--archive", os.path.join(tmp, "y"), "--prod", path,
                                "1:0.3:" + path], stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
            said = p.stdout.decode()
            check("take that line out" in said and not os.path.exists(os.path.join(tmp, "x")),
                  "%s is refused: %s" % (extra, said.strip()[-160:]))

        print("== the table")
        d, j = job("broken", broken=(3,))
        j.run()
        rows = ws.stored(j.joined()).split("|")
        check(len(rows) == 4 and rows[2].split()[2] == "failed" and "coordinates" in rows[2], "a reason: %s" % rows[2])
        check(rows[0].split()[:6] == ["1", "0.3", "done", "production", "2", "2"], "done: %s" % rows[0])
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print("FAILED" if rt.failures else "OK")
    return 1 if rt.failures else 0


if __name__ == "__main__":
    sys.exit(main())
