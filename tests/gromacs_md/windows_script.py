"""The job script gensub writes for all umbrella windows in one job (#1506),
run with a stand-in for gmx, so that what a test reads is what the job wrote.

The stand-in's "tpr" is the .mdp.  It keeps count of its steps in fake.steps
(`wNN eq|prod FROM TO`) and does what fake.mode in the run folder says:
`wNN eq|prod MODE`, MODE one of  term (stopped early, exit 0, a final
structure all the same), code (all written, exit 1), empty (pull files without
a data line), hang (half the steps and a checkpoint, then waits to be killed),
refuse (will not go on from a checkpoint).
"""
import glob
import os
import re
import signal
import subprocess
import sys
import time

import run_tests as rt

FAKE = r'''#!%s
import os, re, sys, time
a = sys.argv[1:]
opt = dict(zip(a[1:], a[2:]))
w = os.path.basename(os.getcwd())
if a[0] == "grompp":
    if "BROKEN" in open(opt["-c"]).read():
        print("Fatal error:\nnumber of coordinates does not match <topology>\n\nFor more information see the web")
        sys.exit(1)
    open(opt["-o"], "w").write(open(opt["-f"]).read())
    sys.exit(0)
if a[0] != "mdrun":
    sys.exit(0)
part = "eq" if opt["-s"] == "eq.tpr" else "prod"
mode = ""
if os.path.exists("../fake.mode"):
    for line in open("../fake.mode"):
        f = line.split()
        if f[:2] == [w, part]:
            mode = f[2]
mdp = open(opt["-s"]).read()
last = int(re.findall(r"(?m)^nsteps\s*=\s*(\d+)", mdp)[-1])
dt = float(re.findall(r"(?m)^dt\s*=\s*(\S+)", mdp)[-1])
first = 0
if "-cpi" in opt:
    if mode == "refuse":
        print("Fatal error:\nChecksum wrong for file 'md.log'\n\nFor more information see the web")
        sys.exit(1)
    first = int(open(opt["-cpi"]).read())
to = last // 2 if mode in ("term", "hang") else last
how = "a" if "-cpi" in opt else "w"
with open(opt["-g"], how) as h:
    for step in (first, to):
        h.write("           Step           Time\n%%15d %%14.5f\n\n" %% (step, step * dt))
    if mode != "hang":
        h.write("Finished mdrun on rank 0\n")
for f in ("-px", "-pf"):
    with open(opt[f], how) as h:
        h.write("# pull\n@ title\n" if how == "w" else "")
        if mode != "empty":
            h.write("%%g 0.5\n" %% (to * dt))
open("../fake.steps", "a").write("%%s %%s %%d %%d\n" %% (w, part, first, to))
open(opt["-cpo"], "w").write(str(to))
if mode == "hang":
    time.sleep(600)
open(opt["-c"], "w").write("final\n")
sys.exit(1 if mode == "code" else 0)
''' % sys.executable


def fakeGmx(folder):
    path = os.path.join(folder, "gmx")
    with open(path, "w") as h:
        h.write(FAKE)
    os.chmod(path, 0o755)
    return path


class Job(object):
    """A run folder that holds gromacs.gmxwin, its archive and topol.top."""

    def __init__(self, home, d, nprocs=1):
        self.d = d
        sub = os.path.join(d, "subParams")
        with open(sub, "w") as h:
            h.write(" -Q Shell\n -H localtest\n -d localhost\n -c GROMACS\n -n %d\n -N 1\n -r %s\n"
                    " -i gromacs.gmxwin\n -o gromacs.gmxlog\n -f %s/submit__w\n -S ecceSession\n"
                    " -C ecceMdDynamics\n" % (nprocs, d, d))
        rc, out = rt.run([os.path.join(home.home, "scripts", "gensub"), "-v", "-p", sub],
                         env=home.env, cwd=d)
        rt.check(rc == 0, "gensub wrote the job script" + ("" if rc == 0 else ": " + str(out)[-600:]))
        self.p = None

    def start(self):
        self.p = subprocess.Popen(["sh", os.path.join(self.d, "submit__w")], cwd=self.d,
                                  start_new_session=True, stdout=subprocess.DEVNULL,
                                  stderr=subprocess.DEVNULL)

    def run(self):
        self.start()
        self.p.wait()
        return self.status()

    def status(self):
        with open(os.path.join(self.d, ".ecce.status")) as h:
            return h.read().strip()

    def until(self, pattern, seconds=120):
        end = time.time() + seconds
        while time.time() < end:
            if re.search(pattern, self.joined()):
                return True
            if self.p.poll() is not None:
                break
            time.sleep(0.05)
        return re.search(pattern, self.joined()) is not None

    def stop(self, sig=signal.SIGTERM):
        os.killpg(self.p.pid, sig)
        self.p.wait()

    def joined(self):
        """As the monitor joins them (Join= in gromacs.desc)."""
        text = ""
        for f in sorted(glob.glob(os.path.join(self.d, "w[0-9]*", "ecce-window")),
                        key=lambda f: (len(f), f)):
            with open(f) as h:
                text += h.read()
        return text

    def rows(self):
        return [line.split()[1:] for line in self.joined().splitlines()]


def stored(text):
    """WINDOWSTATE as the parser gives it for a joined table."""
    p = subprocess.run([sys.executable, os.path.join(rt.PARSERS, "gromacs.windows")],
                       input=text.encode(), stdout=subprocess.PIPE)
    out = p.stdout.decode()
    return out.split("values:\n", 1)[1].rsplit("\nEND", 1)[0] if "values:\n" in out else ""
