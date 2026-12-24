#!/usr/bin/env python3
"""The spring of a pull at the first step, with the real gmx: Na+ and Cl- in water.

An equilibration, a pull after it and a pull that goes on with the first one.
The spring must start at the present distance (no force), and in the second pull
where the first left it.  --long: 20 ps of equilibration at 0.01 nm/ps instead
of 2 ps and 0.1 nm/ps.  Skipped (77) without gmx.
"""
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import run_tests as rt  # noqa: E402
from pull_test import keys, tag, xvg  # noqa: E402
from run_tests import PARSERS, check  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(HERE))
DATA = os.path.join(ROOT, "tests", "apps", "fixtures", "umbrella-nacl", "pull")
LONG = "--long" in sys.argv
EQ, RATE, K, STEPS = (10000, 0.01, 1000, 500) if LONG else (1000, 0.1, 1000, 500)


def ndx(path, gro):
    lines = open(gro).read().splitlines()
    names = [l[5:10].strip() for l in lines[2:2 + int(lines[1])]]
    with open(path, "w") as h:
        for name, atoms in (("System", range(len(names))), ("A", [names.index("NA")]), ("B", [names.index("CL")])):
            h.write("[ %s ]\n%s\n" % (name, "\n".join(str(i + 1) for i in atoms)))


def main():
    gmx = rt.find_gmx()
    if gmx is None:
        print("SKIP: gmx is not installed")
        return 77
    base = os.path.expanduser("~/.cache")
    os.makedirs(base, exist_ok=True)
    tmp = tempfile.mkdtemp(prefix="gmx-pullclock-", dir=base)
    env = dict(os.environ, GMX_MAXBACKUP="-1")

    def stage(name, gro, interaction, steps, resume, top="", change=None):
        d = os.path.join(tmp, name)
        os.mkdir(d)
        p = subprocess.run([sys.executable, os.path.join(PARSERS, "md.gmxtask")], capture_output=True,
                           input=rt.model("ecceMdDynamics", interaction=interaction, dynamics=rt.dyn(steps, resume),
                                          files=tag("WriteTrajectory", 1) + tag("CoordinatesSoluteFreq", 50),
                                          top=top).encode())
        text = p.stdout.decode()
        for old, new in (change or {}).items():
            assert old in text
            text = text.replace(old, new)
        for f, content in (("gromacs.mdp", text), ("topol.top", open(os.path.join(DATA, "topol.top")).read())):
            with open(os.path.join(d, f), "w") as h:
                h.write(content)
        shutil.copy(gro, os.path.join(d, "conf.gro"))
        ndx(os.path.join(d, "i.ndx"), gro)
        for args in (["grompp", "-f", "gromacs.mdp", "-n", "i.ndx", "-maxwarn", "2"],
                     ["mdrun", "-ntmpi", "1", "-ntomp", "1", "-px", "pullx.xvg", "-pf", "pullf.xvg"]):
            r = subprocess.run([gmx, "-quiet"] + args, cwd=d, env=env, capture_output=True, text=True)
            if r.returncode:
                check(False, "%s: gmx %s\n%s" % (name, args[0], r.stderr[-800:]))
                raise SystemExit(1)
        if os.path.exists(os.path.join(d, "traj_comp.xtc")):
            os.rename(os.path.join(d, "traj_comp.xtc"), os.path.join(d, "traj.xtc"))
        k = keys(text)
        x = f = None
        if "pull" in k:
            x, f = (xvg(os.path.join(d, n)) for n in ("pullx.xvg", "pullf.xvg"))
            print("  %s: clock %s, distance %.3f nm, first force %.1f, last %.1f kJ/(mol nm)"
                  % (name, x[0][0], x[0][1], f[0][1], f[-1][1]))
        return dict(dir=d, gro=os.path.join(d, "confout.gro"), keys=k, x=x, f=f, text=text)

    def windows(run, first):
        """Each window's frame has the distance pullx.xvg gives for its time."""
        out = os.path.join(run["dir"], "windows")
        r = subprocess.run([sys.executable, os.path.join(ROOT, "scripts", "ecce_umbrella.py"), "extract", run["dir"],
                            "--spacing", "0.02", "--out", out], env=dict(env, PATH=os.path.dirname(gmx) + ":" +
                                                                         env["PATH"]), capture_output=True, text=True)
        files = sorted(os.listdir(out)) if os.path.isdir(out) else []
        check(r.returncode == 0 and len(files) > 1, "windows from a pull that starts at %g ps %s"
              % (first, r.stderr[-300:]))
        seen = {round(t, 3): x for t, x in run["x"]}
        worst = 1.0 if not files else 0.0
        for name in files:
            lines = open(os.path.join(out, name)).read().splitlines()
            t = float(lines[0].split("t=")[1].split()[0])
            a, b = ([float(l[20 + 8 * i:28 + 8 * i]) for i in range(3)]
                    for l in (next(l for l in lines[2:] if l[5:10].strip() == n) for n in ("NA", "CL")))
            box = [float(v) for v in lines[-1].split()[:3]]
            d = sum((q - p - s * round((q - p) / s)) ** 2 for p, q, s in zip(a, b, box)) ** 0.5
            worst = max(worst, abs(d - seen[round(t, 3)]))
        check(worst < 0.003, "their frames are at the distances of the pull (off by %.4f nm)" % worst)

    try:
        eq = stage("equilibrate", os.path.join(DATA, "conf.gro"), "", EQ, False)
        ended = tag("ProviderEndTime", EQ * 0.002) + tag("ProviderEndStep", EQ)
        inter = (tag("GmxPull", 1) + tag("GmxPullGroup1", "A") + tag("GmxPullGroup2", "B") + tag("GmxPullRate", RATE)
                 + tag("GmxPullK", K))
        old = stage("clock-of-equilibration", eq["gro"], inter, 50, True, ended, {
            "tinit                    = 0\n": "tinit                    = %g\n" % (EQ * 0.002)})
        ahead = K * RATE * EQ * 0.002
        check(abs(old["f"][0][1] - ahead) < 5, "with the clock of the equilibration the spring is ahead: %.0f" % ahead)
        one = stage("pull", eq["gro"], inter, STEPS, True, ended)
        check(one["x"][0][0] == 0 and abs(one["f"][0][1]) < 5, "a new pull starts at 0 ps with no force")
        t, x, f = one["x"][0] + one["f"][0][1:]
        told = "".join(l + "&#10;" for l in one["text"].splitlines()
                       if l.split("=")[0].strip().startswith(("pull", "dt", "nsteps", "tinit")))
        two = stage("pull-on", one["gro"], inter, STEPS, True,
                    tag("ProviderEndTime", STEPS * 0.002) + tag("ProviderEndStep", STEPS) +
                    "<ProviderPull>%s</ProviderPull>\n" % told + tag("ProviderPullPoint", "%r %r %r" % (t, x, f)))
        check(abs(two["x"][0][0] - STEPS * 0.002) < 1e-6, "a pull that goes on keeps the clock")
        spring = [r["x"][i][1] + r["f"][i][1] / K for r, i in ((one, -1), (two, 0))]
        check(abs(spring[0] - spring[1]) < 0.002, "and the spring: %.4f nm, then %.4f nm" % tuple(spring))
        windows(one, 0)
        windows(two, STEPS * 0.002)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print("FAILED: %d" % len(rt.failures) if rt.failures else "PASSED")
    return 1 if rt.failures else 0


if __name__ == "__main__":
    sys.exit(main())
