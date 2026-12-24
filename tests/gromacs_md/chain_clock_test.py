#!/usr/bin/env python3
"""The clock of dynamics tasks after one another, with the real gmx: Na+ and Cl- in water.

Equilibrate, two dynamics tasks after it (the second a checkpoint resume as well)
and an umbrella window: each must start at the time the one before it ended, and
annealing must run over the task's own time.  Skipped (77) without gmx.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import run_tests as rt  # noqa: E402
from pull_clock_test import DATA, ndx  # noqa: E402
from pull_test import keys, tag  # noqa: E402
from run_tests import PARSERS, check  # noqa: E402

STEPS, LAST = 100, 0.2


def main():
    gmx = rt.find_gmx()
    if gmx is None:
        print("SKIP: gmx is not installed")
        return 77
    base = os.path.expanduser("~/.cache")
    os.makedirs(base, exist_ok=True)
    tmp = tempfile.mkdtemp(prefix="gmx-chainclock-", dir=base)

    def gmxrun(d, *args):
        r = subprocess.run([gmx, "-quiet"] + list(args), cwd=d, capture_output=True, text=True,
                           env=dict(os.environ, GMX_MAXBACKUP="-1"))
        if r.returncode:
            check(False, "gmx %s\n%s" % (args[0], r.stderr[-800:]))
            raise SystemExit(1)

    def times(d):
        """The times of the energy blocks in the log."""
        text = open(os.path.join(d, "md.log")).read()
        return [float(m) for m in re.findall(r"^ +Step +Time\n +\d+ +(\S+)", text, re.M)]

    def stage(name, gro, resume, before=None, interaction="", dynamics=""):
        d = os.path.join(tmp, name)
        os.mkdir(d)
        top = ""
        if before:
            # As the calculation editor sums the .mdp before; the steps are what older versions sent too.
            m = {k: float(before["keys"].get(k, "0")) for k in ("tinit", "init-step", "nsteps", "dt")}
            top = tag("ProviderEndTime", "%.12g" % (m["tinit"] + (m["init-step"] + m["nsteps"]) * m["dt"]))
            top += tag("ProviderEndStep", "%d" % (m["init-step"] + m["nsteps"]))
        text = subprocess.run([sys.executable, os.path.join(PARSERS, "md.gmxtask")], capture_output=True, check=True,
                              input=rt.model("ecceMdDynamics", interaction=interaction, top=top, dynamics=rt.dyn(
                                  STEPS, resume) + dynamics, files=tag("PrintMD", 1) + tag("PrintMDFreq", 20)
                                             ).encode()).stdout.decode()
        with open(os.path.join(d, "gromacs.mdp"), "w") as h:
            h.write(text)
        shutil.copy(os.path.join(DATA, "topol.top"), d)
        shutil.copy(gro, os.path.join(d, "conf.gro"))
        ndx(os.path.join(d, "i.ndx"), gro)
        gmxrun(d, "grompp", "-f", "gromacs.mdp", "-n", "i.ndx", "-maxwarn", "2")
        gmxrun(d, "mdrun", "-ntmpi", "1", "-ntomp", "1")
        t = times(d)
        print("  %s: %g to %g ps" % (name, t[0], t[-1]))
        return dict(dir=d, gro=os.path.join(d, "confout.gro"), keys=keys(text), t=t, text=text)

    def follows(what, run, start):
        check(abs(run["t"][0] - start) < 1e-6 and abs(run["t"][-1] - start - LAST) < 1e-6,
              "%s runs from %g to %g ps (%g to %g)" % (what, start, start + LAST, run["t"][0], run["t"][-1]))

    try:
        eq = stage("equilibrate", os.path.join(DATA, "conf.gro"), False)
        follows("the first task", eq, 0)
        one = stage("dynamics", eq["gro"], True, eq)
        follows("dynamics after an equilibration", one, LAST)
        two = stage("dynamics-2", one["gro"], True, one)
        follows("dynamics after dynamics", two, 2 * LAST)
        # mdrun's own checkpoint: 0.1 ps more of the same run.
        gmxrun(two["dir"], "convert-tpr", "-s", "topol.tpr", "-extend", "0.1", "-o", "more.tpr")
        gmxrun(two["dir"], "mdrun", "-s", "more.tpr", "-cpi", "state.cpt", "-noappend", "-ntmpi", "1", "-ntomp", "1")
        os.replace(os.path.join(two["dir"], "md.part0002.log"), os.path.join(two["dir"], "md.log"))
        t = times(two["dir"])
        check(abs(t[0] - 3 * LAST) < 1e-6 and abs(t[-1] - 3 * LAST - 0.1) < 1e-6,
              "a checkpoint resume keeps that clock (%g to %g ps)" % (t[0], t[-1]))
        window = stage("window", eq["gro"], True, eq, tag("GmxPull", 1) + tag("GmxPullGroup1", "A")
                       + tag("GmxPullGroup2", "B") + tag("GmxPullRate", 0) + tag("GmxPullK", 1000))
        follows("an umbrella window after its equilibration", window, LAST)
        hot = stage("anneal", eq["gro"], True, eq, dynamics=tag("UseAnnealing", 1) + tag("FinalAnnealTemp", 400)
                    + tag("InitAnnealTime", 0) + tag("FinalAnnealTime", LAST))
        said = [float(v) for v in hot["keys"]["annealing-time"].split()]
        follows("a task with annealing", hot, LAST)
        check(abs(said[0] - hot["t"][0]) < 1e-6 and abs(said[1] - hot["t"][-1]) < 1e-6,
              "and the annealing runs from its first to its last step (%s)" % said)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print("FAILED: %d" % len(rt.failures) if rt.failures else "PASSED")
    return 1 if rt.failures else 0


if __name__ == "__main__":
    sys.exit(main())
