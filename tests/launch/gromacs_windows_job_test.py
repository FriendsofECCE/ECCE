#!/usr/bin/env python3
"""All umbrella windows in one job (#1506), launched through ECCE.

Na+ Cl- in water, three windows with an equilibration and a production each,
packed by `ecce-umbrella pack` and run by the real Launch, gensub, job monitor
and job store:

  * the archive of start structures arrives byte for byte, the table of the
    windows (WINDOWSTATE) changes while the job runs, the results of every
    window come back and the calculation is Complete;
  * one damaged window: the others finish, the calculation is Incomplete and
    says which window it was and why;
  * the job stopped by SIGTERM (local folder only): Incomplete, the finished
    window's results are there.

    tests/launch/gromacs_windows_job_test.py [--build DIR] [--server] [--keep]

--server stores the calculations on a data server instead of a local folder.
Exit status 77 (CTest SKIP) without gmx or the built binaries.
"""
import argparse
import glob
import os
import shutil
import signal
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
for d in ("gromacs_md", "apps", "launch"):
    sys.path.insert(0, os.path.join(REPO, "tests", d))

import harness  # noqa: E402
from harness import say  # noqa: E402

EQ, PROD = 1000, 6000                # 2 ps, 12 ps
TARGETS = (0.28, 0.31, 0.34)
RESULTS = ("topol.tpr", "pullf.xvg", "pullx.xvg", "confout.gro", "md.log")
failures = []


def check(ok, what):
    say("  %s %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        failures.append(what)
    return ok


def content(path):
    with open(path, "rb") as h:
        return h.read()


def makeInputs(gmx, tmp):
    """The two .mdp, a relaxed box and its topology."""
    import umbrella_test as ut
    import windows_job_test as wj
    rt = ut.rt
    home = rt.Home(tmp, gmx)
    start, top = ut.build(gmx, tmp)
    em = rt.stage(gmx, home, tmp, "em", "ecceMdOptimize", dict(rt.STAGES[0][2]), start,
                  nprocs=2, topology=top)
    npt = em and rt.stage(gmx, home, tmp, "npt", "ecceMdEquilibrate",
                          dict(interaction=ut.pull_inter(0, ut.K, TARGETS[1]),
                               dynamics=rt.dyn(1000, False, npt=True)),
                          em["gro"], nprocs=2, topology=top)
    if not npt:
        return None

    def spec(steps, resume):
        return dict(interaction=ut.pull_inter(0, ut.K, TARGETS[0]),
                    dynamics=rt.dyn(steps, resume, npt=True))
    eq = wj.mdp(tmp, "eq.mdp", "ecceMdEquilibrate", spec(EQ, False))
    prod = wj.mdp(tmp, "prod.mdp", "ecceMdDynamics", spec(PROD, True))
    return eq, prod, npt["gro"], top


def pack(folder, eq, prod, gro, top, damaged=0):
    import umbrella_test as ut
    os.makedirs(folder)
    rows = []
    for i, distance in enumerate(TARGETS, 1):
        source = gro
        if i == damaged:                 # one atom fewer than the topology
            with open(gro) as h:
                lines = h.read().splitlines()
            source = os.path.join(folder, "damaged.gro")
            with open(source, "w") as h:
                h.write("\n".join([lines[0], str(int(lines[1]) - 1)] + lines[2:-2] + lines[-1:]) + "\n")
        rows.append("%d:%.4f:%s" % (i, distance, source))
    deck = os.path.join(folder, "gromacs.gmxwin")
    archive = os.path.join(folder, "window_starts.gmxtgz")
    res = ut.umbrella("pack", "--out", deck, "--archive", archive, "--eq", eq, "--prod", prod, *rows)
    check(res.get("windows") == len(TARGETS), "ecce-umbrella pack: %s" % res)
    shutil.copy(top, os.path.join(folder, "topol.gmxtop"))
    shutil.copy(gro, os.path.join(folder, "start.gro"))
    return deck, archive


def folderOf(s, url):
    if url.startswith("file://"):
        return url[len("file://"):].rstrip("/")
    return os.path.join(s.fixture.stateDir(), "htdocs", "Ecce", "users", s.user(),
                        *url.rstrip("/").split("/")[-3:])      # project, study, task


def table(folder):
    """The stored table: the state of each window, [] before there is one."""
    for path in glob.glob(os.path.join(folder, "Props", "WINDOWSTATE*")):
        with open(path, errors="replace") as h:
            text = h.read()
        text = text[text.index(">", text.index("<string")) + 1:] if "<string" in text else text
        rows = [row.split("<")[0].split() for row in text.split("|")]
        return [r[2] for r in rows if len(r) > 5 and r[0].isdigit()]
    return []


def stopJob(rundir):
    """SIGTERM to the job script and its mdrun, not to ECCE's monitor."""
    pids = []
    for p in os.listdir("/proc"):
        try:
            if p.isdigit() and os.path.realpath("/proc/%s/cwd" % p).startswith(os.path.realpath(rundir)):
                argv = content("/proc/%s/cmdline" % p).split(b"\0")
                if any(b"submit__" in a for a in argv) or os.path.basename(argv[0]).startswith(b"gmx"):
                    pids.append(int(p))
        except OSError:
            continue
    for pid in sorted(pids):
        try:
            os.kill(pid, signal.SIGTERM)
        except OSError:
            pass
    return len(pids)


def follow(s, url, folder, seconds, whenSeen=None):
    """Wait for the end; every table that was stored while the job ran."""
    seen, state, end = [], "", time.time() + seconds
    while time.time() < end:
        state = s.state_of(url)
        now = table(folder)
        if state in ("submitted", "running") and now and (not seen or seen[-1] != now):
            seen.append(now)
            if whenSeen:
                whenSeen(now)
        if state in ("completed", "loaded", "unsuccessful", "failed", "killed", "system_failure"):
            break
        time.sleep(1)
    return state, seen


def results(folder, number):
    return [f for f in RESULTS
            if glob.glob(os.path.join(folder, "Outputs", "w%02d_%s*" % (number, f)))]


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build")
    ap.add_argument("--server", action="store_true")
    ap.add_argument("--keep", action="store_true")
    args = ap.parse_args()
    build = harness.buildtree.find(args.build)
    gmx = shutil.which("gmx")
    if not gmx:
        harness.skip("gmx is not installed")
    harness.prerequisites(build, ())
    s = harness.Session(build, "gmxwinsrv" if args.server else "gmxwin", {"GROMACS": gmx},
                        local=not args.server, keep=args.keep)
    tmp = os.path.join(s.state, "windows")
    shutil.rmtree(tmp, ignore_errors=True)
    os.makedirs(tmp)
    try:
        inputs = makeInputs(gmx, tmp)
        if not check(inputs is not None, "a relaxed box was made"):
            return 1
        s.registerMachine("localhost", "Shell", {"GROMACS": gmx})
        if not check(s.services(True), "services came up"):
            return 1

        def launched(name, damaged=0):
            say("== " + name)
            rundir = os.path.join(s.state, "run-" + name)
            deck, archive = pack(os.path.join(tmp, name), *inputs, damaged=damaged)
            extra = ["input=" + os.path.join(tmp, name, f)
                     for f in ("window_starts.gmxtgz", "topol.gmxtop", "start.gro")]
            url, out = s.create(name, "gromacs_md_dynamics", deck, "gromacs.gmxwin", rundir,
                                extra=["queue=normal", "procs=2"] + extra)
            if not check(url is not None, "the calculation was made"):
                say(out)
                return None
            rc, out = s.launch(url)
            if not check(rc == 0, "submitted"):
                say(out[-1500:])
                return None
            sent = harness.runFiles(rundir, "window_starts.gmxtgz")
            check(len(sent) == 1 and content(sent[0]) == content(archive),
                  "the archive arrived in the run folder byte for byte")
            return url, folderOf(s, url), rundir

        job = launched("good")
        if job:
            state, seen = follow(s, job[0], job[1], 900)
            check(state in ("completed", "loaded"), "the job ended as %s %s" % (state, s.reason_of(job[0])))
            check(any("running" in t for t in seen) and len(seen) >= 2,
                  "the table changed while the job ran: %s" % seen)
            check(table(job[1]) == ["done"] * 3, "and says done for all at the end: %s" % table(job[1]))
            for i in (1, 2, 3):
                check(results(job[1], i) == list(RESULTS), "window %d came back: %s" % (i, results(job[1], i)))
            check(os.path.exists(os.path.join(job[1], "Outputs", "ecce-windows.txt")),
                  "the table is among the outputs")

        job = launched("damaged", damaged=2)
        if job:
            state, seen = follow(s, job[0], job[1], 900)
            why = s.reason_of(job[0])
            check(state == "unsuccessful", "the job ended as %s" % state)
            check("2 of 3 umbrella windows are finished" in why and "window 2 at 0.31" in why
                  and "coordinate" in why, "the reason names the window: %s" % why)
            check(table(job[1]) == ["done", "failed", "done"], "the table: %s" % table(job[1]))
            check([bool(results(job[1], i)) for i in (1, 2, 3)] == [True, False, True],
                  "the results of the other two came back")

        job = None if args.server else launched("stopped")
        if job:
            stopped = []

            def stopSecond(now):
                if now[:2] == ["done", "running"] and not stopped:
                    stopped.append(stopJob(job[2]))
            state, seen = follow(s, job[0], job[1], 900, stopSecond)
            why = s.reason_of(job[0])
            check(bool(stopped) and stopped[0] > 0, "SIGTERM in window 2 to %s processes" % stopped)
            check(state == "unsuccessful", "the job ended as %s" % state)
            check("1 of 3 umbrella windows are finished" in why and "window 2 at 0.31" in why
                  and "window 3 was not run" in why, "the reason: %s" % why)
            check(results(job[1], 1) == list(RESULTS) and not results(job[1], 3),
                  "the finished window's results came back")
    finally:
        left = s.stop()
        check(args.keep or not left, "nothing left running")
    say("FAILED: %d" % len(failures) if failures else "all ok")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
