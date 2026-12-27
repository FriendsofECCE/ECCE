#!/usr/bin/env python3
"""All umbrella windows in one job (#1506), against one task per window.

Na+ Cl- in TIP3P water: a short pull, four windows cut from it, run as today's
window tasks and as one job from `ecce-umbrella pack`, both through
md.gmxtask, gromacs.launchpp and the job script gensub writes.  A window's
.mdp must be the same, the mean distances and the PMF agree within the noise;
a damaged window must not stop the others, and a job stopped halfway keeps
the finished windows.  Exit 77 (SKIP) without gmx.
Environment: NTHREADS (4), KEEP=1 keeps the folder.
"""
import json
import os
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import time

import umbrella_test as ut
from umbrella_test import K, NT, pull_inter, rt, umbrella
from run_tests import check, run

EQ, PROD = 1000, 10000        # 2 ps, 20 ps
SPACING, FROM, TO = 0.03, 0.26, 0.36


def settings(path):
    """Key and value of each line, spacing and comments left out."""
    out = []
    with open(path) as h:
        for line in h:
            line = line.split(";")[0].strip()
            if line:
                out.append(re.sub(r"\s*=\s*", " = ", line))
    return out


def mdp(tmp, name, calc, spec):
    rc, out = run([os.path.join(rt.PARSERS, "md.gmxtask")], input=rt.model(calc, **spec).encode())
    check(rc == 0, "md.gmxtask wrote " + name)
    path = os.path.join(tmp, name)
    with open(path, "w") as h:
        h.write(out)
    return path


def job(home, tmp, name, windows, eq, prod, start, top):
    """The windows as one job; returns its folder after the run."""
    d = os.path.join(tmp, "run-" + name)
    os.makedirs(d)
    rows = ["%d:%.4f:%s" % (i + 1, w["target"], w["file"]) for i, w in enumerate(windows)]
    res = umbrella("pack", "--out", os.path.join(d, "gromacs.gmxwin"),
                   "--archive", os.path.join(d, "window_starts.gmxtgz"), "--eq", eq, "--prod", prod, *rows)
    check(res.get("windows") == len(windows), "ecce-umbrella pack: %s" % res)
    shutil.copy(top, os.path.join(d, "topol.top"))
    shutil.copy(start, os.path.join(d, "conf.gro"))
    with open(os.path.join(d, "postParams"), "w") as h:
        h.write("inputFile: gromacs.gmxwin\nnumProcs: %d\nrunDir: %s\n" % (NT, d))
    rc, out = run([os.path.join(rt.PARSERS, "gromacs.launchpp"), "-p", "postParams"], cwd=d)
    check(rc == 0 and "accepted" in out, "gromacs.launchpp accepts the first window")
    if rc:
        print(out)
    with open(os.path.join(d, "subParams"), "w") as h:
        h.write(" -Q Shell\n -H localtest\n -d localhost\n -c GROMACS\n -n %d\n -N 1\n -r %s\n"
                " -i gromacs.gmxwin\n -o gromacs.gmxlog\n -f %s/submit__w\n -S ecceSession\n"
                " -C ecceMdDynamics\n" % (NT, d, d))
    rc, out = run([os.path.join(home.home, "scripts", "gensub"), "-v", "-p",
                   os.path.join(d, "subParams")], env=home.env, cwd=d)
    check(rc == 0, "gensub wrote the job script")
    if rc:
        print(out)
    return d


def states(d):
    with open(os.path.join(d, "ecce-windows.txt")) as h:
        return [line.split(None, 7) for line in h]


def main():
    rt.verbose = "-v" in sys.argv
    gmx = rt.find_gmx()
    if gmx is None:
        print("SKIP: gmx is not installed")
        return 77
    base = os.environ.get("UMBRELLA_TMP") or os.path.expanduser("~/.cache")
    os.makedirs(base, exist_ok=True)
    tmp = tempfile.mkdtemp(prefix="gmx-windows-", dir=base)
    try:
        home = rt.Home(tmp, gmx)
        start, top = ut.build(gmx, tmp)
        em = rt.stage(gmx, home, tmp, "em", "ecceMdOptimize", dict(rt.STAGES[0][2]), start,
                      nprocs=NT, topology=top)
        npt = em and rt.stage(gmx, home, tmp, "npt", "ecceMdEquilibrate",
                              dict(interaction=pull_inter(0, K, 0.25), dynamics=rt.dyn(2500, False, npt=True)),
                              em["gro"], nprocs=NT, topology=top)
        pull = npt and rt.stage(gmx, home, tmp, "pull", "ecceMdDynamics",
                                dict(interaction=pull_inter(0.02, K), dynamics=rt.dyn(5000, True, npt=True),
                                     files=ut.files_traj(50)), npt["gro"], nprocs=NT, topology=top)
        if not pull:
            return 1
        ws = umbrella("extract", pull["rundir"], "--spacing", str(SPACING), "--from", str(FROM),
                      "--to", str(TO), "--out", os.path.join(tmp, "windows")).get("windows", [])
        check(len(ws) >= 3, "%d windows were cut from the pull" % len(ws))
        if len(ws) < 3:
            return 1

        def spec(steps, resume, w):
            return dict(interaction=pull_inter(0, K, w["target"]), dynamics=rt.dyn(steps, resume, npt=True))

        single = []
        for i, w in enumerate(ws):
            e = rt.stage(gmx, home, tmp, "s%d-eq" % i, "ecceMdEquilibrate", spec(EQ, False, w),
                         w["file"], nprocs=NT, topology=top)
            p = e and rt.stage(gmx, home, tmp, "s%d" % i, "ecceMdDynamics", spec(PROD, True, w),
                               e["gro"], nprocs=NT, topology=top)
            if not p:
                return 1
            single.append((e["rundir"], p["rundir"]))

        print("== the same windows as one job")
        eq = mdp(tmp, "eq.mdp", "ecceMdEquilibrate", spec(EQ, False, ws[0]))
        prod = mdp(tmp, "prod.mdp", "ecceMdDynamics", spec(PROD, True, ws[0]))
        d = job(home, tmp, "all", ws, eq, prod, npt["gro"], top)
        run(["sh", os.path.join(d, "submit__w")], cwd=d)
        with open(os.path.join(d, ".ecce.status")) as h:
            status = h.read().strip()
        check(status == "0", "exit status 0 when every window is finished (%s)" % status)
        check([s[3] for s in states(d)] == ["done"] * len(ws), "every window says done: %s" % states(d))
        folders = []
        for i, (e, p) in enumerate(single):
            w = os.path.join(d, "w%02d" % (i + 1))
            check(settings(os.path.join(w, "eq.mdp")) == settings(os.path.join(e, "gromacs.mdp")),
                  "window %d: the equilibration's settings are those of a window task" % (i + 1))
            check(settings(os.path.join(w, "prod.mdp")) == settings(os.path.join(p, "gromacs.mdp")),
                  "window %d: the production's settings are those of a window task" % (i + 1))
            f = os.path.join(tmp, "all-w%02d" % (i + 1))
            os.makedirs(f)
            for name in ("topol.tpr", "pullf.xvg", "pullx.xvg"):
                shutil.copy(d + "/w%02d_%s" % (i + 1, name), os.path.join(f, name))
            folders.append(f)
        a = umbrella("wham", *([p for _, p in single] + ["--temp", "300", "--bins", "60"]))
        b = umbrella("wham", *(folders + ["--temp", "300", "--bins", "60"]))
        check("error" not in a and "error" not in b, "WHAM ran on both")
        #  20 ps near the barrier wander more than 0.02 nm: two runs may differ by
        #  as much as each one's own halves do.
        for i, (m, n) in enumerate(zip(a["drift"], b["drift"])):
            noise = max(0.02, abs(m["shift"]) + abs(n["shift"]))
            check(abs(m["mean"] - n["mean"]) < noise, "window %d: mean distance %.3f and %.3f nm (noise %.3f)"
                  % (i + 1, m["mean"], n["mean"], noise))
        #  The PMF is a difference: compare its shape, not its zero.
        pa = dict(zip(a["pmf"]["distance"], a["pmf"]["pmf"]))
        xb, yb = b["pmf"]["distance"], b["pmf"]["pmf"]
        diff = []
        for x, y in pa.items():
            if max(FROM, xb[0]) <= x <= min(TO, xb[-1]):    # beyond the windows only the tails
                j = min(range(len(xb)), key=lambda k: abs(xb[k] - x))
                diff.append(None if y is None or yb[j] is None else y - yb[j])
        #  A bin these short runs never visited has no value; many of them would be a hole.
        empty = diff.count(None)
        check(empty <= 3, "%d of %d distances have no value in one of the two" % (empty, len(diff)))
        diff = [v for v in diff if v is not None]
        mean = sum(diff) / len(diff)
        rms = (sum((v - mean) ** 2 for v in diff) / len(diff)) ** 0.5
        check(rms < 2.5, "the two PMFs differ by %.2f kJ/mol (rms, under kT)" % rms)

        print("== stopped in the second window, as by a time limit")
        d = job(home, tmp, "stop", ws, eq, prod, npt["gro"], top)
        p = subprocess.Popen(["sh", os.path.join(d, "submit__w")], cwd=d, start_new_session=True)
        live = os.path.join(d, "w02", "ecce-window")
        line = ""
        until = time.time() + 600
        while p.poll() is None and time.time() < until and " running production" not in line:
            time.sleep(0.2)
            if os.path.exists(live):
                with open(live) as h:
                    line = h.read()
        time.sleep(1)
        os.killpg(p.pid, signal.SIGTERM)
        p.wait()
        with open(os.path.join(d, ".ecce.status")) as h:
            status = h.read().strip()
        check(status == "302", "the job says it was interrupted (status %s)" % status)
        with open(os.path.join(d, "gromacs.gmxlog")) as h:
            check("ECCE-WINDOWS stopped:" in h.read(), "and its output that it was told to stop, no crash")
        check([s[3] for s in states(d)][:2] == ["done", "running"], "the table is joined at the stop")
        got = []
        for i in range(len(ws)):
            with open(os.path.join(d, "w%02d" % (i + 1), "ecce-window")) as h:
                got.append(h.read().split()[3])
        check(got == ["done", "running"] + ["waiting"] * (len(ws) - 2), "states left behind: %s" % got)
        check(not os.path.exists(os.path.join(d, "w02", "confout.gro")),
              "a stopped mdrun leaves no final structure")
        check(os.path.exists(d + "/w01_pullf.xvg") and not os.path.exists(d + "/w02_pullf.xvg"),
              "only the finished window's results are laid out to be fetched")

        print("== one window damaged on purpose")
        bad = [dict(w) for w in ws]
        with open(ws[1]["file"]) as h:
            lines = h.read().splitlines()
        bad[1]["file"] = os.path.join(tmp, "broken.gro")
        with open(bad[1]["file"], "w") as h:       # one atom fewer than the topology
            h.write("\n".join([lines[0], str(int(lines[1]) - 1)] + lines[2:-2] + lines[-1:]) + "\n")
        d = job(home, tmp, "bad", bad, eq, prod, npt["gro"], top)
        run(["sh", os.path.join(d, "submit__w")], cwd=d)
        with open(os.path.join(d, ".ecce.status")) as h:
            status = h.read().strip()
        got = states(d)
        check(status == "231", "the job is not Complete (status %s)" % status)
        check([s[3] for s in got] == ["done", "failed"] + ["done"] * (len(ws) - 2),
              "the other windows finished: %s" % [s[3] for s in got])
        check(len(got[1]) == 8 and "coordinate" in got[1][7], "the reason is GROMACS's: %s" % got[1][7:])
        with open(os.path.join(d, "gromacs.gmxlog")) as h:
            text = h.read()
        check(re.search(r"not finished: window 2 \(.* nm\) - setting status", text), "the log names window 2")

        print("== an ECCE that takes the input for one run's .mdp")
        p = subprocess.run([gmx, "grompp", "-f", "gromacs.gmxwin", "-c", "conf.gro", "-p", "topol.top",
                            "-o", "old.tpr", "-maxwarn", "999"], cwd=d, stdout=subprocess.PIPE,
                           stderr=subprocess.STDOUT)
        check(p.returncode != 0 and not os.path.exists(os.path.join(d, "old.tpr")), "grompp refuses it")
    finally:
        if os.environ.get("KEEP"):
            print("kept", tmp)
        else:
            shutil.rmtree(tmp, ignore_errors=True)
    print("FAILED" if rt.failures else "OK")
    return 1 if rt.failures else 0


if __name__ == "__main__":
    sys.exit(main())
