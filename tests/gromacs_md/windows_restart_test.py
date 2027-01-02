#!/usr/bin/env python3
"""A job of all umbrella windows killed in the middle of window 2 of 3 and run
again (#1506), with GROMACS itself: window 1 is not touched, window 2 goes on
from its checkpoint, and no step is missing or run twice.  Under a minute.
Exit 77 (SKIP) without gmx.  Environment: NTHREADS (4), KEEP=1.
"""
import os
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import time

import umbrella_test as ut
import windows_job_test as wj
import windows_script as ws
from umbrella_test import K, NT, pull_inter, rt, umbrella
from run_tests import check, run

EQ, PROD = 500, 6000
RESULTS = ("topol.tpr", "pullf.xvg", "pullx.xvg", "confout.gro", "md.log")


def often(gmx, tmp):
    """gmx with a checkpoint every second instead of every 5 minutes: a job
    killed outright leaves only what was written before."""
    path = os.path.join(tmp, "gmx")
    with open(path, "w") as h:
        h.write("#!%s\nimport os, sys\na = [%r] + sys.argv[1:]\nif '-cpt' in a:\n"
                "    a[a.index('-cpt') + 1] = '0.015'\nos.execv(a[0], a)\n" % (sys.executable, gmx))
    os.chmod(path, 0o755)
    return path


def content(path):
    with open(path, "rb") as h:
        return h.read()


def stamp(d, n):
    paths = [os.path.join(d, "w%02d_%s" % (n, f)) for f in RESULTS] + \
            [os.path.join(d, "w%02d" % n, f) for f in RESULTS]
    return [(os.stat(p).st_mtime_ns, content(p)) for p in paths]


def times(path):
    with open(path) as h:
        return [float(l.split()[0]) for l in h if l[0] not in "#@"]


def main():
    rt.verbose = True
    gmx = rt.find_gmx()
    if gmx is None:
        print("SKIP: gmx is not installed")
        return 77
    base = os.path.expanduser("~/.cache")
    os.makedirs(base, exist_ok=True)
    tmp = tempfile.mkdtemp(prefix="gmx-restart-", dir=base)
    try:
        home = rt.Home(tmp, often(gmx, tmp))
        start, top = ut.build(gmx, tmp)
        em = rt.stage(gmx, home, tmp, "em", "ecceMdOptimize", dict(rt.STAGES[0][2]), start,
                      nprocs=NT, topology=top)
        npt = em and rt.stage(gmx, home, tmp, "npt", "ecceMdEquilibrate",
                              dict(interaction=pull_inter(0, K, 0.31), dynamics=rt.dyn(1000, False, npt=True)),
                              em["gro"], nprocs=NT, topology=top)
        if not npt:
            return 1

        def spec(steps, resume):
            return dict(interaction=pull_inter(0, K, 0.28), dynamics=rt.dyn(steps, resume, npt=True))
        d = os.path.join(tmp, "job")
        os.makedirs(d)
        res = umbrella("pack", "--out", os.path.join(d, "gromacs.gmxwin"),
                       "--archive", os.path.join(d, "window_starts.gmxtgz"),
                       "--eq", wj.mdp(tmp, "eq.mdp", "ecceMdEquilibrate", spec(EQ, False)),
                       "--prod", wj.mdp(tmp, "prod.mdp", "ecceMdDynamics", spec(PROD, True)),
                       *["%d:%.4f:%s" % (i + 1, x, npt["gro"]) for i, x in enumerate((0.28, 0.31, 0.34))])
        check(res.get("windows") == 3, "ecce-umbrella pack: %s" % res)
        shutil.copy(top, os.path.join(d, "topol.top"))
        shutil.copy(npt["gro"], os.path.join(d, "conf.gro"))
        with open(os.path.join(d, "postParams"), "w") as h:
            h.write("inputFile: gromacs.gmxwin\nnumProcs: %d\nrunDir: %s\n" % (NT, d))
        rc, out = run([os.path.join(rt.PARSERS, "gromacs.launchpp"), "-p", "postParams"], cwd=d)
        check(rc == 0, "gromacs.launchpp made the index groups")
        job = ws.Job(home, d, nprocs=NT)

        print("== killed in the production of window 2")
        job.start()
        w2 = os.path.join(d, "w02")
        #  Window 1 runs first: on a loaded host its 6000 steps take minutes.
        check(job.until("ECCE-WINDOW 2 .* running production", seconds=600), "window 2 runs")
        until = time.time() + 60
        while time.time() < until and job.p.poll() is None and not os.path.exists(w2 + "/state.cpt"):
            time.sleep(0.05)
        job.stop(signal.SIGKILL)
        time.sleep(0.5)
        check([r[2] for r in job.rows()] == ["done", "running", "waiting"], "left behind: %s" % job.rows())
        out = subprocess.run([gmx, "dump", "-cp", w2 + "/state.cpt"], stdout=subprocess.PIPE,
                             stderr=subprocess.DEVNULL).stdout.decode()
        at = re.search(r"^step = (\d+)", out, re.M)
        at = int(at.group(1)) if at else 0
        check(0 < at < PROD, "its checkpoint is at step %d of %d" % (at, PROD))
        kept, eqLog = stamp(d, 1), content(w2 + "/eq.log")

        print("== run again")
        check(job.run() == "0", "the job is complete: %s" % job.status())
        check([r[2] for r in job.rows()] == ["done"] * 3, "every window is done")
        check(stamp(d, 1) == kept, "window 1: files and their dates are unchanged")
        check(content(w2 + "/eq.log") == eqLog, "the equilibration of window 2 was not run again")
        said = re.search(r"continuing from step (\d+)", content(w2 + "/mdrun.out").decode())
        check(said and int(said.group(1)) == at, "GROMACS went on from step %s" % (said and said.group(1)))
        log = content(w2 + "/md.log").decode()
        last = [int(x) for x in re.findall(r"^ +Step +Time\n +(\d+)", log, re.M)][-1]
        check(last == PROD, "%d steps before the checkpoint + %d after it = %d, planned %d"
              % (at, last - at, last, PROD))
        for f in ("pullx.xvg", "pullf.xvg"):
            two, three = times(os.path.join(d, "w02_" + f)), times(os.path.join(d, "w03_" + f))
            check(two == three, "%s has the times of an unbroken run, none twice (%d)" % (f, len(two)))
    finally:
        if os.environ.get("KEEP"):
            print("kept", tmp)
        else:
            shutil.rmtree(tmp, ignore_errors=True)
    print("FAILED" if rt.failures else "OK")
    return 1 if rt.failures else 0


if __name__ == "__main__":
    sys.exit(main())
