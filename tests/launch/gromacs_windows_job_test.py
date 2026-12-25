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
    window's results are there. Reset for Rerun and Launch keep them, also when
    the run folder no longer has that window; so does Reconnect; the last
    launch computes only what is left;
  * a result file that arrives shorter than it is in the run folder is named
    and not stored, and the next launch brings it.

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
        if state in ("submitted", "running") and now:
            if not seen or seen[-1] != now:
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


def held(folder, number):
    """The stored results of a window, byte for byte."""
    return dict((os.path.basename(p), content(p))
                for p in glob.glob(os.path.join(folder, "Outputs", "w%02d_*" % number)))


def runFolder(rundir):
    return os.path.dirname(harness.runFiles(rundir, "window_starts.gmxtgz")[-1])


class Stop(object):
    """Stops the job once in window 2, of this run and not of the one before."""

    def __init__(self, rundir):
        self.rundir, self.since, self.count = rundir, time.time(), 0

    def __call__(self, now):
        if self.count or now[:2] != ["done", "running"]:
            return
        for path in harness.runFiles(self.rundir, "ecce-window"):
            if os.path.basename(os.path.dirname(path)) == "w02" and \
                    os.path.getmtime(path) > self.since and b" running " in content(path):
                self.count = stopJob(self.rundir)


SHORT_COPY = """#!/bin/sh
# cp, but w02_md.log loses its last 1000 bytes on its way out of the run folder
PATH=%s; export PATH
cp "$@" || exit
for to; do :; done
for from; do
  case "$from" in */w02_md.log)
    [ -d "$to" ] && ! [ "$to" -ef "$(dirname "$from")" ] &&
      truncate -s -1000 "$to/w02_md.log" && echo "$from" >> "%s";;
  esac
done
exit 0
"""


def shortCopy(s, seen):
    """This session copies w02_md.log back 1000 bytes short, each time; `seen`
    gets a line for each. Not a wrong size from the monitor: ECCE asks the run
    folder itself. Returns the undo."""
    scripts = os.path.join(s.home, "scripts")     # first in the session's PATH
    real = os.path.realpath(scripts)
    os.unlink(scripts)
    os.mkdir(scripts)
    for name in os.listdir(real):
        os.symlink(os.path.join(real, name), os.path.join(scripts, name))
    own = os.path.join(scripts, "cp")
    with open(own, "w") as h:
        h.write(SHORT_COPY % (os.environ["PATH"], seen))
    os.chmod(own, 0o755)

    def undo():
        shutil.rmtree(scripts)
        os.symlink(real, scripts)
    return undo


def again(s, job, finished):
    """Reset for Rerun and Launch."""
    rc, out = s.driver("rerun", job[0])
    check(rc == 0 and "%d of 3 windows" % len(finished) in out, "Reset for Rerun says what it keeps: %s"
          % out.strip()[-200:])
    check(s.state_of(job[0]) == "ready", "and the calculation is Ready")
    check(all(results(job[1], i) == list(RESULTS) for i in finished),
          "the results of windows %s are still stored" % (finished,))
    rc, out = s.launch(job[0])
    if not check(rc == 0, "submitted again"):
        say(out[-1500:])
    return rc == 0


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
            s.driver("setmeta", url, "umbrella.role", "windows")   # as "Run all windows" makes it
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
            stop = Stop(job[2])
            state, seen = follow(s, job[0], job[1], 900, stop)
            why = s.reason_of(job[0])
            check(stop.count > 0, "SIGTERM in window 2 to %d processes" % stop.count)
            check(state == "unsuccessful", "the job ended as %s" % state)
            check("1 of 3 umbrella windows are finished" in why and "window 2 at 0.31" in why
                  and "window 3 was not run" in why, "the reason: %s" % why)
            check(results(job[1], 1) == list(RESULTS) and not results(job[1], 3),
                  "the finished window's results came back")
            first = held(job[1], 1)

            say("== stopped once more, window 1 held only in ECCE")
            folder = runFolder(job[2])
            for p in glob.glob(os.path.join(folder, "w01*")):
                shutil.rmtree(p) if os.path.isdir(p) else os.unlink(p)
            stop = Stop(job[2])
            if again(s, job, (1,)):
                state, seen = follow(s, job[0], job[1], 900, stop)
                check(stop.count > 0 and state == "unsuccessful", "stopped in window 2, ended as %s" % state)
                check(os.path.isdir(os.path.join(folder, "w01")) and
                      not os.path.exists(os.path.join(folder, "w01", "md.log")),
                      "window 1 was not computed again")
                check(table(job[1])[:1] == ["done"] and held(job[1], 1) == first,
                      "its stored results are the same: %s" % table(job[1]))

            say("== Reconnect")
            #  The monitor of the stopped job lives a little longer than the
            #  job's state says; ECCE refuses a second one until it is gone.
            for _ in range(30):
                rc, out = s.driver("reconnect", job[0])
                if rc == 0 or "previous monitor still running" not in out:
                    break
                time.sleep(1)
            check(rc == 0, "reconnected: %s" % out.strip()[-200:])
            state, seen = follow(s, job[0], job[1], 300)
            check(state == "unsuccessful", "it ended as %s %s" % (state, s.reason_of(job[0])))
            check(held(job[1], 1) == first and table(job[1])[:1] == ["done"],
                  "window 1, which the machine does not have, is still there: %s" % table(job[1]))

            say("== and to the end")
            if again(s, job, (1,)):
                state, seen = follow(s, job[0], job[1], 900)
                check(state in ("completed", "loaded"), "the job ended as %s %s" % (state, s.reason_of(job[0])))
                check(table(job[1]) == ["done"] * 3, "all windows are done: %s" % table(job[1]))
                check(held(job[1], 1) == first and
                      not os.path.exists(os.path.join(folder, "w01", "md.log")),
                      "window 1 is the one of the first run")
                check(results(job[1], 2) == list(RESULTS) and results(job[1], 3) == list(RESULTS),
                      "windows 2 and 3 came back")

        seen = os.path.join(tmp, "short-copies")
        undo = shortCopy(s, seen)
        try:
            job = launched("short")
            state = follow(s, job[0], job[1], 900)[0] if job else ""
        finally:
            undo()
        if job:
            check(os.path.exists(seen) and content(seen).count(b"\n") == 2,
                  "the file was copied twice, short both times")
            why = s.reason_of(job[0])
            check(state == "unsuccessful" and "w02_md.log (arrived short: " in why,
                  "a short file makes it %s: %s" % (state, why))
            check(results(job[1], 2) == [f for f in RESULTS if f != "md.log"],
                  "it is not stored, the others are: %s" % results(job[1], 2))
            check(results(job[1], 1) == list(RESULTS) and results(job[1], 3) == list(RESULTS),
                  "windows 1 and 3 are whole")
            log = os.path.join(runFolder(job[2]), "w02", "md.log")
            made = os.path.getmtime(log)
            if again(s, job, (1, 3)):
                state = follow(s, job[0], job[1], 900)[0]
                check(state in ("completed", "loaded"), "the next launch ends as %s %s"
                      % (state, s.reason_of(job[0])))
                check(results(job[1], 2) == list(RESULTS) and os.path.getmtime(log) == made,
                      "it brings the file, and computes nothing")
    finally:
        left = s.stop()
        check(args.keep or not left, "nothing left running")
    say("FAILED: %d" % len(failures) if failures else "all ok")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
