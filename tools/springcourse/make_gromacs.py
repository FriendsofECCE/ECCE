#!/usr/bin/env python3
"""The spring-course MD lab in ECCE: umbrella sampling of chain A off the 2BEG fibril (#564).

Stages, each run once its predecessor has finished on the cluster:

    make_gromacs.py setup      study + Prepare/Optimize/NPT/Pull tasks; Prepare set and launched
    make_gromacs.py optimize   Optimize set and launched          (after Prepare)
    make_gromacs.py npt        NPT, every chain restrained         (after Optimize)
    make_gromacs.py pull       chain A pulled off chain B along z  (after NPT)
    make_gromacs.py windows [--max-distance D]
                               umbrella windows made, their equilibrations launched  (after Pull)
    make_gromacs.py windows-prod  window productions launched     (after their equilibrations)

Settings follow the lab (gromos53a6 + SPC, 0.1 M NaCl, box 6.560 x 4.362 x 12 nm
with the fibril at a fifth of z, 310 K, pull 0.01 nm/ps with k 1000 for 500 ps).
Windows are 2 ns instead of the lab's 10 ns to keep the course allocation's use
low; spacing 0.2 nm.  Runs on CPUs: ECCE cannot yet ask Slurm for GPUs (#526).

Tasks are made and edited by headless ECCE apps on DISPLAY (an Xvfb) through
their test hooks; launches go through the running ECCE session with
ecce-launch (LAUNCH_DISPLAY, default :3), as the QM set does.
"""
import os
import signal
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
PDB = os.path.join(REPO, "tests", "gromacs_md", "fixtures", "2beg_model1.pdb")
DATA = os.path.join(os.environ.get("ECCE_LOCAL_DATA", os.path.expanduser("~/.ECCE-local")), "users", "local")
PROJ = os.path.join(DATA, os.environ.get("SPRING_PROJECT", "springcourse"), "md-umbrella")
WORK = os.environ.get("SPRING_WORK", "/tmp/springcourse-md")
MACHINE = os.environ.get("SPRING_MACHINE", "Kebnekaise")
PROCS = os.environ.get("SPRING_PROCS", "28")
KINDS = ("prepare", "optimize", "equilibrate", "dynamics")
CHAINS = "ABCDE"
RATE, K, PULL_STEPS = "0.01", "1000", "250000"
BOX_Z = 12.0
# Windows stop well short of GROMACS's limit of 0.49 x box z for a pull
# distance (5.9 nm here): an umbrella's spring lets the distance wander past
# its target, and NPT shrinks the box a little.
MAX_DISTANCE = 5.0


def say(*a):
    print(*a, flush=True)


def subdirs(d):
    return sorted(x for x in os.listdir(d) if not x.startswith(".") and os.path.isdir(os.path.join(d, x)))


class Hooked:
    """An ECCE app started with a command-file test hook."""

    def __init__(self, binary, env_var, cmdfile, outfile):
        os.makedirs(WORK, exist_ok=True)
        for f in (cmdfile, outfile):
            if os.path.exists(f):
                os.unlink(f)
        open(cmdfile, "w").close()
        self.cmdfile, self.outfile, self.count = cmdfile, outfile, 0
        env = dict(os.environ, GTK_THEME="Adwaita", ECCE_FEEDBACK_STDERR="1")
        env[env_var] = WORK if env_var == "ECCE_TEST_MDED" else cmdfile
        if env_var == "ECCE_TEST_ORGANIZER":
            env["ECCE_TEST_ORGANIZER_ANSWERS"] = outfile
        self.log = open(os.path.join(WORK, binary + ".log"), "a")
        self.proc = subprocess.Popen(["ecce-" + binary], env=env, stdout=self.log,
                                     stderr=subprocess.STDOUT, start_new_session=True)
        time.sleep(15)

    def cmd(self, line, timeout=300):
        with open(self.cmdfile, "a") as h:
            h.write(line + "\n")
        self.count += 1
        end = time.time() + timeout
        while time.time() < end:
            if os.path.exists(self.outfile):
                lines = open(self.outfile).read().splitlines()
                if len(lines) >= self.count:
                    ans = lines[self.count - 1]
                    ans = ans[len(line) + 2:] if ans.startswith(line + ": ") else ans
                    say("  %s -> %s" % (line[:70], ans[:200]))
                    return ans
            time.sleep(0.3)
        say("  %s -> TIMEOUT" % line[:70])
        return "TIMEOUT"

    def close(self, quit_cmd="quit"):
        with open(self.cmdfile, "a") as h:
            h.write(quit_cmd + "\n")
        try:
            self.proc.wait(30)
        except subprocess.TimeoutExpired:
            # ecce-<app> is a wrapper: the app itself is its child, and left
            # running it can put up its own cluster login dialog.
            os.killpg(self.proc.pid, signal.SIGTERM)


def organizer():
    return Hooked("organizer", "ECCE_TEST_ORGANIZER", os.path.join(WORK, "org.cmd"),
                  os.path.join(WORK, "org.out"))


def editor(binary, app):
    return Hooked(binary, "ECCE_TEST_MDED", os.path.join(WORK, app + ".cmd"), os.path.join(WORK, app + ".out"))


def study_dir():
    studies = [d for d in subdirs(PROJ)]
    if len(studies) != 1:
        sys.exit("make_gromacs: expected one study in %s, found %s" % (PROJ, studies))
    return os.path.join(PROJ, studies[0])


def tasks():
    """kind -> task folder; File > New names them Prepare, Optimize, Equilibrate, Dynamics."""
    s = study_dir()
    names = dict(zip(KINDS, ("Prepare", "Optimize", "Equilibrate", "Dynamics")))
    return {k: os.path.join(s, n) for k, n in names.items() if os.path.isdir(os.path.join(s, n))}


def url(path):
    return "file://" + path.rstrip("/") + "/"


def state(path):
    for l in open(os.path.join(path, ".ecce-meta"), errors="replace"):
        if "ecce:state" in l:
            return l.rstrip("\n").split("\t")[-1]
    return "?"


def launch(paths, wall):
    env = dict(os.environ, DISPLAY=os.environ.get("LAUNCH_DISPLAY", ":3"))
    subprocess.run(["ecce-launch", "on=" + MACHINE, "procs=" + PROCS, "wall=" + wall] + list(paths), env=env)


def setup():
    os.makedirs(os.path.dirname(PROJ), exist_ok=True)
    subprocess.run(["ecce-mkdir", "-p", PROJ])
    org = organizer()
    try:
        if not subdirs(PROJ):
            org.cmd("new %s gromacs_md_study" % url(PROJ))
        s = study_dir()
        for k in KINDS:
            if k not in tasks():
                org.cmd("new %s gromacs_md_%s" % (url(s), k))
    finally:
        org.close()
    t = tasks()
    say("tasks: %s" % {k: os.path.basename(v) for k, v in t.items()})
    if state(t["prepare"]) != "Created":
        return
    ed = editor("gmxprepare", "GMXPrepare")
    try:
        ed.cmd("open " + url(t["prepare"]))
        for k, v in (("source", "protein"), ("structure", PDB), ("ff", "gromos53a6"), ("water", "spc"),
                     ("ignh", "1"), ("merge", "0"), ("size", "6.560 4.362 12"),
                     ("center", "3.280 2.181 2.4"), ("neut", "1"), ("conc", "0.1")):
            ed.cmd("set %s %s" % (k, v))
        ed.cmd("fields")
        ed.cmd("save")
    finally:
        ed.close()
    say("prepare: %s" % state(t["prepare"]))
    launch([t["prepare"]], "0:30")


def md(kind, steps, wall):
    binary, app = ("mdoptimize", "MDOptimize") if kind == "optimize" else ("mddynamics", "MDDynamics")
    t = tasks()
    ed = editor(binary, app)
    try:
        ed.cmd("open " + url(t[kind]))
        ed.cmd("set-steps %s" % steps)
        extra = ["emtol = 1000"] if kind == "optimize" else ["nstenergy = 500"]
        if kind != "optimize":
            ed.cmd("ensemble-set npt")
            ed.cmd("temperature-set 310")
        if kind == "equilibrate":
            for c in CHAINS:
                ed.cmd("run-set chain:%s 1" % c)
        if kind == "dynamics":
            ed.cmd("run-set chain:B 1")
            for k, v in (("groups", "Chain_A = mol:Protein_chain_A\\nChain_B = mol:Protein_chain_B"),
                         ("pull", "1"), ("pullgroup1", "Chain_B"), ("pullgroup2", "Chain_A"),
                         ("pullgeom", "0"), ("pullrate", RATE), ("pullk", K)):
                ed.cmd("run-set %s %s" % (k, v))
            # z only, as the lab; a frame every 0.05 nm of pull
            extra += ["pull-coord1-dim = N N Y", "nstxout-compressed = 2500"]
        ed.cmd("run-set extra " + "\\n".join(extra))
        ed.cmd("run")
        ed.cmd("save")
    finally:
        ed.close()
    say("%s: %s" % (kind, state(t[kind])))
    launch([t[kind]], wall)


def pull_reach(task):
    """The largest pull distance in pullx.xvg (a stopped run may end mid-line)."""
    top = 0.0
    for l in open(os.path.join(task, "Outputs", "pullx.xvg"), errors="replace"):
        f = l.split()
        if len(f) >= 2 and l[0] not in "#@":
            try:
                top = max(top, float(f[1]))
            except ValueError:
                pass
    return top


def windows(max_distance):
    if max_distance >= 0.45 * BOX_Z:
        sys.exit("make_gromacs: --max-distance %.2f is too close to 0.49 x box z (%.2f nm)"
                 % (max_distance, 0.49 * BOX_Z))
    t = tasks()
    pull_state = state(t["dynamics"])
    if pull_state != "Complete":
        # GROMACS stops a pull that outruns half the box; its trajectory is
        # still good up to the stop, so use it if it covers every window.
        reach = pull_reach(t["dynamics"])
        if reach < max_distance:
            sys.exit("make_gromacs: the Pull is %s and reached only %.2f nm (< %.2f)"
                     % (pull_state, reach, max_distance))
        say("Pull is %s but reached %.2f nm: windows up to %.2f nm" % (pull_state, reach, max_distance))
    s = study_dir()
    before = set(subdirs(s))
    org = organizer()
    try:
        org.cmd("umbrellawindows %s 0.2 - %g 50000 1000000" % (url(t["dynamics"]), max_distance), 3600)
    finally:
        org.close()
    new = [os.path.join(s, d) for d in subdirs(s) if d not in before]
    say("%d window tasks" % len(new))
    # A production starts from its equilibration's output: windows-prod.
    eq = [d for d in new if d.endswith("-eq")]
    if eq:
        launch(eq, "0:30")


def windows_prod():
    s = study_dir()
    ready = []
    for d in subdirs(s):
        eq = os.path.join(s, d + "-eq")
        if d.startswith("Dynamics-w") and os.path.isdir(eq) and state(eq) == "Complete" \
                and state(os.path.join(s, d)) == "Ready":
            ready.append(os.path.join(s, d))
    say("%d window productions to launch" % len(ready))
    if ready:
        launch(ready, "4:00")


def main():
    if not os.environ.get("DISPLAY"):
        sys.exit("make_gromacs: set DISPLAY to an Xvfb for the headless apps")
    stage = sys.argv[1] if len(sys.argv) > 1 else ""
    if stage == "setup":
        setup()
    elif stage == "optimize":
        md("optimize", "50000", "0:30")
    elif stage == "npt":
        md("equilibrate", "50000", "1:00")
    elif stage == "pull":
        md("dynamics", PULL_STEPS, "4:00")
    elif stage == "windows":
        cap = MAX_DISTANCE
        if "--max-distance" in sys.argv:
            cap = float(sys.argv[sys.argv.index("--max-distance") + 1])
        windows(cap)
    elif stage == "windows-prod":
        windows_prod()
    else:
        sys.exit(__doc__)
    for k, v in sorted(tasks().items()):
        say("%-12s %-10s %s" % (k, state(v), os.path.basename(v)))


if __name__ == "__main__":
    main()
