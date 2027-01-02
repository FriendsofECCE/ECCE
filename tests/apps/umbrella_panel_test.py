#!/usr/bin/env python3
"""Umbrella sampling (#762) through the Organizer and the Pull Force panel.

A stored GROMACS study holds a completed Dynamics pull task (Na+ and Cl-,
rate 0.01, k 6000) with the files of a real pull run from
fixtures/umbrella-nacl.  Then

  1. the Organizer hook `umbrellawindows` makes the -eq and production tasks:
     names, links, each task's own window .gro, Ready, and an .mdp with
     pull-coord1-rate 0 and the step count asked for;
  2. real window runs (the fixture's pullf.xvg, and the distances that go
     with it) go into the first production tasks, which are set Complete;
  3. the Builder's Umbrella sampling page finds windows, runs WHAM, exports
     the CSV and draws the PMF.

    tests/apps/umbrella_panel_test.py [--build build-cmake] [--png FILE]

Exit status 77 (skip) without gmx (for the frames), Xvfb, binaries or the fixture.
"""
import argparse
import glob
import os
import re
import shutil
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tests", "launch"))

import builder_overlay_test as bo  # noqa: E402
import harness  # noqa: E402
#  In front for this import only: this folder has a run_tests.py of its own.
sys.path.insert(0, os.path.join(REPO, "tests", "gromacs_md"))
import windows_script as ws  # noqa: E402
sys.path.remove(os.path.join(REPO, "tests", "gromacs_md"))
from harness import say  # noqa: E402

check = bo.check
FIX = os.path.join(HERE, "fixtures", "umbrella-nacl")
UMB = os.path.join(REPO, "scripts", "ecce_umbrella.py")
EQ_STEPS, PROD_STEPS = 500, 2000


def vector(name, values, units):
    return ('<?xml version="1.0" encoding="UTF-8" standalone="yes" ?>\n'
            '<vector name="%s" rowLabel="Pull Frame" rowLabels="%s" rows="%d" '
            'units="%s">%s</vector>\n'
            % (name, " ".join("%d-A" % (i + 1) for i in range(len(values))),
               len(values), units, "   ".join("%.6f" % v for v in values)))


def xvg(path):
    rows = [l.split() for l in open(path) if l.strip() and l[0] not in "#@"]
    return [[float(v) for v in col] for col in zip(*rows)]


def where(u):
    return u[len("file://"):].rstrip("/")


class Organizer:
    """The Organizer's test hook: lines appended to a file, answers in a log."""

    def __init__(self, s, display, wrappers, env):
        self.cmds = os.path.join(s.state, "organizer.commands")
        self.log = os.path.join(s.state, "organizer.log")
        open(self.cmds, "w").close()
        benv = dict(env, ECCE_TEST_ORGANIZER=self.cmds)
        self.proc = subprocess.Popen([os.path.join(wrappers, "ecce-organizer")],
                                     env=benv, cwd=os.path.join(s.home, "bin"),
                                     stdout=open(self.log, "w"), stderr=subprocess.STDOUT,
                                     start_new_session=True)

    def ask(self, line, timeout=240):
        #  The same line may be asked twice: only what is written from here on
        #  can be its answer.
        begin = os.path.getsize(self.log)
        with open(self.cmds, "a") as h:
            h.write(line + "\n")
        key = "ECCE_TEST_ORGANIZER: " + line + ": "
        end = time.time() + timeout
        while time.time() < end and self.proc.poll() is None:
            with open(self.log, "rb") as h:
                h.seek(begin)
                new = h.read().decode(errors="replace")
            for l in new[:new.rfind("\n") + 1].splitlines():
                if l.startswith("ECCE_TEST_ORGANIZER: " + line.split()[0] + ": ") \
                        and key[:60] in l or l.startswith(key):
                    return l.split(": ", 2)[2]
            time.sleep(0.5)
        return "no answer"

    def stop(self):
        bo.stop(self.proc)


def spacing_check():
    """The overlap warning against ideal window histograms at 310 K, k = 1000:
    each is a Gaussian of width sqrt(RT/k) = 0.051 nm, so even perfect
    sampling overlaps by 4.9 % at 0.2 nm (warned) and 32 % at 0.1 nm."""
    import importlib.machinery, importlib.util, math
    spec = importlib.util.spec_from_loader(
        "ecce_umbrella", importlib.machinery.SourceFileLoader(
            "ecce_umbrella", os.path.join(REPO, "scripts", "ecce_umbrella.py")))
    eu = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(eu)
    sd = math.sqrt(8.314462618e-3 * 310 / 1000)
    hx = [0.3 + 0.001 * i for i in range(1500)]
    bad = 0
    for spacing, warned in ((0.2, True), (0.1, False)):
        hists = [[math.exp(-0.5 * ((x - (0.6 + spacing * k)) / sd) ** 2) for x in hx]
                 for k in range(4)]
        ov = [o["overlap"] for o in eu.overlaps(hx, hists)]
        ok = all((o < eu.MIN_OVERLAP) == warned for o in ov)
        print("%s overlap warning at %.1f nm: %s (overlaps %s)" % (
            "ok  " if ok else "FAIL", spacing, "fires" if warned else "quiet",
            ", ".join("%.1f %%" % (100 * o) for o in ov)))
        bad += not ok
    return bad


def mdpLines(text):
    """The settings of an .mdp without its comments, which carry the task's name."""
    return [l.split(";")[0].split() for l in text.splitlines() if l.split(";")[0].strip()]


def table(item, joined):
    """The state lines the job script wrote, through the parser the monitor
    calls and into the property."""
    with open(os.path.join(item, "Props", "WINDOWSTATE"), "w") as f:
        f.write('<?xml version="1.0" encoding="UTF-8" standalone="yes" ?>\n'
                '<string name="WINDOWSTATE" units="NA">%s</string>\n' % ws.stored(joined))


def windowRun(w, to):
    """A stored window's results as a job sends them; the fixture keeps the
    force only, and the spring in its .mdp gives the distance."""
    shutil.copy(os.path.join(w, "pullf.xvg"), to + "pullf.xvg")
    if os.path.exists(os.path.join(w, "pullx.xvg")):
        shutil.copy(os.path.join(w, "pullx.xvg"), to + "pullx.xvg")
        return
    mdp = open(os.path.join(w, "gromacs.mdp")).read()
    k, centre = [float(re.search(r"pull-coord1-%s\s*=\s*(\S+)" % x, mdp).group(1)) for x in ("k", "init")]
    t, f = xvg(os.path.join(w, "pullf.xvg"))[:2]
    with open(to + "pullx.xvg", "w") as h:
        h.writelines("%.4f\t%.6g\n" % (a, centre - b / k) for a, b in zip(t, f))


def runAll(s, org, display, env, wrappers, args, png, pull, sdir, base, wins, last):
    """`<pull>-windows`: its input against the .mdp of the window tasks made
    above, the table on the page while it runs, and WHAM over both kinds."""
    ans = org.ask("umbrellarunall %s 0.04 0.24 1.2 %d %d" % (pull, EQ_STEPS, PROD_STEPS), 600)
    m = re.match(r"ok (\d+) \| (file://\S+)", ans)
    if not check(m is not None, "umbrellarunall made a calculation: %s" % ans[:160]):
        return
    n, url = int(m.group(1)), m.group(2)
    item = where(url)
    check(os.path.basename(item) == base + "-windows", "it is called %s-windows" % base)
    check(s.driver("state", url)[1].strip() == "ready", "and is Ready")
    check(sorted(os.listdir(os.path.join(item, "Inputs")))[:1] and
          not os.path.exists(os.path.join(item, "Inputs", "gromacs.mdp")), "it holds no .mdp of one run")
    deck = open(os.path.join(item, "Inputs", "gromacs.gmxwin")).read()
    rows = [l.split() for l in deck.splitlines() if l.startswith("%window ")]
    check(len(rows) == n and [int(r[1]) for r in rows] == list(range(last + 1, last + n + 1)),
          "%d windows, numbered on from %d" % (n, last + 1))
    sections = dict(p.split("\n", 1) for p in deck.split("%section ")[1:])
    for name, task in (("equilibration", "-w01-eq"), ("production", "-w01")):
        single = open(os.path.join(sdir, base + task, "Inputs", "gromacs.mdp")).read()
        together = sections.get(name, "").replace("@ECCE_WINDOW_DISTANCE@", rows[0][2])
        a, b = mdpLines(single), mdpLines(together)
        diff = [x for x in a + b if (x in a) != (x in b)]
        check(a and not diff, "the %s has the settings of a window task: %s" % (name, diff))

    #  The job's own script with a stand-in for gmx: the first windows finish,
    #  the next one fails, one is stopped, the rest never run.
    outputs = os.path.join(item, "Outputs")
    os.makedirs(outputs, exist_ok=True)
    os.makedirs(os.path.join(item, "Props"), exist_ok=True)
    done = min(len(wins), n - 3)
    if not check(done >= 2, "enough windows for every state: %d" % n):
        return
    rundir = os.path.join(s.state, "windowjob")
    shutil.rmtree(rundir, ignore_errors=True)
    os.makedirs(os.path.join(rundir, "run"))
    home = ws.rt.Home(rundir, ws.fakeGmx(rundir))
    run = os.path.join(rundir, "run")
    for f in ("gromacs.gmxwin", "window_starts.gmxtgz"):
        shutil.copy(os.path.join(item, "Inputs", f), run)
    with open(os.path.join(run, "topol.top"), "w") as h:
        h.write("[ system ]\n")
    number = [int(r[1]) for r in rows]
    with open(os.path.join(run, "fake.mode"), "w") as h:
        h.write("w%02d eq hang\nw%02d prod term\nw%02d prod hang\n"
                % (number[0], number[done], number[done + 1]))
    script = ws.Job(home, run)
    script.start()
    check(script.until("running equilibration"), "the job script began")
    begun = script.joined()
    script.stop()
    with open(os.path.join(run, "fake.mode"), "a") as h:
        h.write("w%02d eq run\n" % number[0])
    script.start()
    check(script.until(r"ECCE-WINDOW %d \S+ running production" % number[done + 1]), "and came to window %d"
          % number[done + 1])
    script.stop()
    ended = script.joined()
    say("  " + ws.stored(ended)[:300])
    for f in glob.glob(os.path.join(run, "w[0-9]*_*")):
        shutil.copy(f, outputs)
    for i, w in enumerate(wins[:done]):
        windowRun(w, os.path.join(outputs, "w%02d_" % number[i]))

    def job():
        time.sleep(14)
        table(item, begun)
        say("  setstate running: " + org.ask("setstate %s running" % url))
        time.sleep(12)
        table(item, ended)
        say("  setstate failed: " + org.ask("setstate %s failed" % url))
    import threading
    t = threading.Thread(target=job)
    t.start()
    text, shots = bo.runScript(
        s, display, env, wrappers, ["-context", pull],
        ["wait 5000", "umbrellapage", "umbrellaruns", "wait 14000", "umbrellaruns", "wait 14000",
         "umbrellaruns", "wait 500", "shot runs", "umbrellawham", "umbrellastate", "wait 1000",
         "shot whamall", "quit"],
        png, "runall", {"ECCE_PANEL_MODE": args.panel_mode, "ECCE_OPEN_PANEL": "Pull Force",
                        "ECCE_OPEN_PANEL_SIZE": "1000x1000"})
    t.join()
    seen = [[r.split(";") for r in l.split("umbrellaruns ", 1)[1].split(" | ")]
            for l in text.splitlines() if l.startswith("BUILDER: umbrellaruns")]
    if not check(len(seen) == 3 and all(len(r) == 6 for one in seen for r in one),
                 "the table was read three times"):
        say(text[-1500:])
        return
    states = [[r[2] for r in one if r[5] == base + "-windows"] for one in seen]
    check(states[0] == ["not started"] * n, "before the start: %s" % states[0])
    check(states[1] == ["running"] + ["waiting"] * (n - 1), "while it runs: %s" % states[1])
    check(states[2] == ["done"] * done + ["failed", "stopped"] + ["not run"] * (n - done - 2),
          "at the end: %s" % states[2])
    half = "production %g of %g ps" % (PROD_STEPS * 0.001, PROD_STEPS * 0.002)
    check(seen[2][done][3] == half and "stopped before the last step" in seen[2][done][4],
          "a failed window says how far and why: %s" % seen[2][done])
    check(len(seen[2]) == n + last, "the windows with a task of their own are listed too")
    wh = re.search(r"BUILDER: umbrellawham ok windows=\d+ pmf=1 hist=(\d+)", text)
    check(wh and int(wh.group(1)) == 2 * done, "WHAM takes the finished windows of both kinds: %s"
          % (wh.group(1) if wh else "none"))
    if args.png:
        for k in ("runs", "whamall"):
            if k in shots:
                shutil.copy(shots[k], os.path.splitext(args.png)[0] + "-" + k + ".png")
    askedAgain(s, org, display, env, wrappers, args, png, pull, item, url, n, done, ended)


def askedAgain(s, org, display, env, wrappers, args, png, pull, item, url, n, done, ended):
    """"Run all windows" once more: only what is not finished, in the same
    calculation, with the stored results kept."""
    outputs = os.path.join(item, "Outputs")
    ask = "umbrellarunall %s 0.04 0.24 1.2 %d %d"

    def stored():
        return dict((f, os.path.getsize(os.path.join(outputs, f))) for f in os.listdir(outputs))
    before = stored()

    #  An MD job is not parsed again: its stored results stay as they are.
    ans = org.ask("reparseoutputs %s" % url)
    check("skipped" in ans and stored() == before and
          os.path.exists(os.path.join(item, "Props", "WINDOWSTATE")),
          "Re-Parse Outputs refuses it and removes nothing: %s" % ans[:160])

    def again(finished):
        ans = org.ask(ask % (pull, EQ_STEPS, PROD_STEPS), 600)
        check(ans.startswith("ok %d | %s | %d of %d windows are finished and are not run again."
                             % (n, url, finished, n)) and
              ans.rstrip().endswith("is ready to run the other %d windows." % (n - finished)),
              "asked again, with %d finished: %s" % (finished, ans[:300]))
        check(s.driver("state", url)[1].strip() == "ready", "the calculation is Ready")
        note = s.driver("meta", url, "launch.note")[1]
        check("This job runs %d umbrella windows" % (n - finished) in note and
              "The %d finished windows are kept" % finished in note,
              "the Launcher says what it runs: %s" % note.strip()[:200])
    again(done)
    check(stored() == before, "the stored results are kept")

    #  A finished window without one of its results is to be run again.
    number = min(int(f[1:3]) for f in before if re.match(r"w\d\d_", f))
    lost = "w%02d_md.log" % number
    os.remove(os.path.join(outputs, lost))
    again(done - 1)
    text = bo.runScript(s, display, env, wrappers, ["-context", pull],
                        ["wait 5000", "umbrellapage", "umbrellaruns", "quit"], png, "runagain",
                        {"ECCE_PANEL_MODE": args.panel_mode, "ECCE_OPEN_PANEL": "Pull Force"})[0]
    rows = [r.split(";") for l in text.splitlines() if l.startswith("BUILDER: umbrellaruns ")
            for r in l.split("umbrellaruns ", 1)[1].split(" | ")]
    rows = [r for r in rows if len(r) == 6 and r[5] == os.path.basename(item)]
    check(len(rows) == n and rows[0][2] == "failed" and lost in rows[0][4] and "did not arrive" in rows[0][4]
          and rows[1][2] == "done", "the table names what is missing: %s" % rows[:2])

    #  Other settings are other windows, from the beginning.
    ans = org.ask(ask % (pull, EQ_STEPS, 2 * PROD_STEPS), 600)
    m = re.match(r"ok %d \| (file://\S+) \| .*all windows are run from the beginning" % n, ans)
    check(m is not None and m.group(1).rstrip("/") != url.rstrip("/"),
          "a longer production makes a new calculation: %s" % ans[:300])

    #  All finished: nothing is made.
    first = [l for l in ended.splitlines() if l.split()[3] == "done"][0].split()
    rows = [l.split() for l in ended.splitlines()]
    table(item, "".join(" ".join(r[:3] + first[3:]) + "\n" for r in rows))
    for r in rows:
        for f in ("topol.tpr", "pullf.xvg", "pullx.xvg", "confout.gro", "md.log"):
            with open(os.path.join(outputs, "w%02d_%s" % (int(r[1]), f)), "a") as h:
                h.write("x\n")
    made = sorted(os.listdir(os.path.dirname(item)))
    ans = org.ask(ask % (pull, EQ_STEPS, PROD_STEPS), 600)
    check(ans.startswith("ok %d | - | All %d windows are finished" % (n, n)) and
          sorted(os.listdir(os.path.dirname(item))) == made, "all finished, nothing to run: %s" % ans[:200])


def main():
    if spacing_check():
        return 1
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", default=os.path.join(REPO, "build-cmake"))
    ap.add_argument("--png")
    ap.add_argument("--keep", action="store_true")
    ap.add_argument("--fixture", default=FIX, help="folder with pull/ and wNN/ (the full run's too)")
    ap.add_argument("--jacobian", action="store_true")
    ap.add_argument("--windows", type=int, default=0, help="at most this many windows (0: all)")
    ap.add_argument("--clip", action="store_true",
                    help="clip audit of both pages, docked, on a 1366x768 screen")
    ap.add_argument("--panel-mode", default="detail", help="detail (docked) or classic (own window)")
    args = ap.parse_args()
    build = os.path.abspath(args.build)
    gmx = shutil.which("gmx")
    if not gmx:
        harness.skip("gmx is not installed")
    for tool in ("Xvfb", "import"):
        if not shutil.which(tool, path=os.environ.get("PATH", "") + os.pathsep + "/usr/sbin"):
            harness.skip("%s is not installed" % tool)
    if not os.path.isdir(os.path.join(args.fixture, "pull")):
        harness.skip("no fixture in %s" % args.fixture)
    harness.prerequisites(build, ())
    for exe in bo.GUI:
        if not os.access(os.path.join(build, exe), os.X_OK):
            harness.skip("%s is not built in %s" % (exe, build))
    import xdisplay

    s = harness.Session(build, "umbpanel", {"GROMACS": gmx}, local=True, keep=args.keep)
    png = os.path.join(s.state, "png")
    os.makedirs(png, exist_ok=True)
    for exe in bo.GUI:
        harness.link(os.path.join(build, exe), os.path.join(s.home, "bin", exe))
    harness.link(UMB, os.path.join(s.home, "bin", "ecce-umbrella"))
    #  Else ecce-umbrella takes that of an ECCE installed on the computer.
    harness.link(os.path.join(build, "mdanalysis"), os.path.join(s.home, "bin", "mdanalysis"))
    #  WHAM is ecce-numerics, found beside ecce-umbrella: outside ctest no
    #  ECCE_NUMERICS points at the build's.
    harness.link(os.path.join(build, "ecce-numerics"), os.path.join(s.home, "bin", "ecce-numerics"))
    gw = os.path.join(REPO, "packaging", "gateway")
    for name in os.listdir(gw):
        if name.startswith("ecce-"):
            harness.link(os.path.join(gw, name), os.path.join(s.home, "bin", name))
    wrappers = os.path.join(s.state, "wrappers")
    shutil.rmtree(wrappers, ignore_errors=True)
    shutil.copytree(os.path.join(build, "wrappers"), wrappers)
    for entry in os.listdir(wrappers):
        os.chmod(os.path.join(wrappers, entry), 0o755)
    display = org = None
    try:
        s.registerMachine("localhost", "Shell", {"GROMACS": gmx})
        if not check(s.services(True), "services came up"):
            return 1
        rc, out = s.driver("gromacsstudy", s.userUrl(), "umb")
        urls = [l for l in out.splitlines() if l.startswith("file://")]
        if not check(rc == 0 and len(urls) == 4, "a GROMACS study was created"):
            return 1
        study, pull = urls[0], urls[3].rstrip("/") + "/"
        check(s.driver("mdsetup", pull, "localhost", os.path.join(s.state, "run-pull"),
                       s.user(), "queue=normal", "procs=1")[0] == 0, "launch settings stored")
        rc, out = s.driver("mdpull", pull, "0.01", "6000")
        check(rc == 0, "the pull model is stored (rate 0.01, k 6000) %s" % out.strip()[-100:])
        task = where(pull)
        mdp = open(os.path.join(task, "Inputs", "gromacs.mdp")).read()
        check("pull-coord1-rate" in mdp and "= 0.01" in mdp.split("pull-coord1-rate")[1].split("\n")[0],
              "the pull task's .mdp has rate 0.01")

        out_dir = os.path.join(task, "Outputs")
        os.makedirs(out_dir, exist_ok=True)
        for f in os.listdir(os.path.join(args.fixture, "pull")):
            shutil.copy(os.path.join(args.fixture, "pull", f), out_dir)
        px, pf = xvg(os.path.join(out_dir, "pullx.xvg")), xvg(os.path.join(out_dir, "pullf.xvg"))
        props = os.path.join(task, "Props")
        os.makedirs(props, exist_ok=True)
        for key, vals, units in (("PULLTIME", pf[0], "ps"), ("PULLDIST", px[1], "nm"),
                                 ("PULLFORCE", pf[1], "kJ/mol/nm")):
            with open(os.path.join(props, key), "w") as f:
                f.write(vector(key, vals, units))

        display = xdisplay.Display(
            screen="1366x768x24" if args.clip else "1500x1000x24").__enter__()
        env = s.env({"DISPLAY": display.name, "GTK_THEME": "Adwaita",
                     "PATH": wrappers + os.pathsep + s.env()["PATH"]})
        org = Organizer(s, display, wrappers, env)
        time.sleep(12)
        check(org.ask("setstate %s completed" % pull) == "ok", "the pull task is Complete")

        # --- 1: the windows ------------------------------------------------
        t0 = time.time()
        ans = org.ask("umbrellawindows %s 0.04 0.24 1.2 %d %d" % (pull, EQ_STEPS, PROD_STEPS), 600)
        say("umbrellawindows: %s (%.0f s)" % (ans[:160], time.time() - t0))
        names = [n.strip() for n in ans.split("|")]
        m = re.match(r"ok (\d+)", names[0])
        n = int(m.group(1)) if m else 0
        names = names[1:]
        check(n >= 10 and len(names) == 2 * n, "%d windows, %d tasks" % (n, len(names)))
        base = os.path.basename(task)
        ok = n > 0 and all(
            names[2 * i] == "%s-w%02d-eq" % (base, i + 1) and names[2 * i + 1] == "%s-w%02d" % (base, i + 1)
            for i in range(n))
        check(ok, "names run %s-w01-eq, %s-w01, ..." % (base, base))
        sdir = os.path.dirname(task)
        lb = os.path.join(sdir, "linkbase.xml")
        text = open(lb).read() if os.path.exists(lb) else ""
        label = dict((m.group(2), m.group(1)) for m in re.finditer(
            r'xlink:label="(\w+)"\s+xlink:href="([^"]+)"', text.replace("\n", " ")))
        arcs = set(re.findall(r'input_provider"\s+xlink:from="(\w+)"\s+xlink:to="(\w+)"',
                              text.replace("\n", " ")))
        check(bool(arcs), "the study's linkbase holds %d input_provider links" % len(arcs))
        for i in range(min(n, 3)):
            eq, pr = names[2 * i], names[2 * i + 1]
            d = os.path.join(sdir, eq)
            gro = glob.glob(os.path.join(d, "Inputs", "window_%02d.gro" % (i + 1)))
            check(len(gro) == 1, "%s holds its window .gro" % eq)
            for t, steps, tag in ((eq, EQ_STEPS, "eq"), (pr, PROD_STEPS, "prod")):
                f = os.path.join(sdir, t, "Inputs", "gromacs.mdp")
                text = open(f).read() if os.path.exists(f) else ""
                rate = re.search(r"pull-coord1-rate\s*=\s*(\S+)", text)
                nst = re.search(r"nsteps\s*=\s*(\d+)", text)
                check(rate is not None and float(rate.group(1)) == 0 and nst and int(nst.group(1)) == steps,
                      "%s: .mdp has pull-coord1-rate 0 and nsteps %d" % (t, steps))
                # a fixed reference at the window's target: start = yes would add
                # the frame's own distance to init
                init = re.search(r"pull-coord1-init\s*=\s*(\S+)", text)
                check(re.search(r"pull-coord1-start\s*=\s*no", text) and init
                      and 0.24 - 0.02 <= float(init.group(1)) <= 1.2 + 0.02,
                      "%s: pull-coord1-start no, init %s (inside the 0.24-1.2 nm asked for)"
                      % (t, init.group(1) if init else None))
                check(s.driver("state", "file://" + os.path.join(sdir, t))[1].strip() == "ready",
                      "%s is Ready" % t)
            # each -eq follows the pull task, each prod its -eq
            for a, b in ((base, eq), (eq, pr)):
                check((label.get(a), label.get(b)) in arcs, "linked %s -> %s" % (a, b))
        allLinked = all((label.get(base), label.get(names[2 * i])) in arcs and
                        (label.get(names[2 * i]), label.get(names[2 * i + 1])) in arcs
                        for i in range(n))
        check(allLinked, "all %d windows are linked pull -> eq -> prod" % n)

        # --- 2: window runs ------------------------------------------------
        wins = sorted(glob.glob(os.path.join(args.fixture, "w[0-9][0-9]")))
        if args.windows:
            wins = wins[:args.windows]
        for i, w in enumerate(wins):
            prod = os.path.join(sdir, names[2 * i + 1], "Outputs")
            os.makedirs(prod, exist_ok=True)
            windowRun(w, os.path.join(prod, ""))
            org.ask("setstate file://%s completed" % os.path.join(sdir, names[2 * i + 1]))
        check(len(wins) >= 4, "%d window runs stored" % len(wins))

        # --- 3: the panel --------------------------------------------------
        csv = os.path.join(s.state, "pmf.csv")
        shot = os.path.join(png, "umb-pmf.png")
        text, shots = bo.runScript(
            s, display, env, wrappers, ["-context", pull],
            ["wait 6000", "umbrellapage", "umbrellafind 0.04 0.24 1.2",
             "umbrellawham" + (" jacobian" if args.jacobian else ""), "umbrellaexport %s" % csv,
             "umbrellashot %s 900 600" % shot, "umbrellastate", "wait 1500", "shot page",
             "umbrelladetails", "wait 1500", "shot details", "umbrelladetails close",
             "umbrellaanalysis gyrate", "wait 1500", "shot analysis",
             "energyunit kJ/mol", "umbrellaexport %s.hartree hartree" % csv, "energyunit Hartree",
             "umbrellawham begin=2", "umbrellaexport %s.begin" % csv,
             "umbrellawham begin=soon", "quit"],
            png, "umbrella", {"ECCE_PANEL_MODE": args.panel_mode, "ECCE_OPEN_PANEL": "Pull Force",
                              "ECCE_OPEN_PANEL_SIZE": "1000x1000"})
        for l in text.splitlines():
            if l.startswith("BUILDER: umbrella"):
                say(l)
        find = re.search(r"BUILDER: umbrellafind ok windows=(\d+)", text)
        check(find and int(find.group(1)) > 0, "umbrellafind listed windows (%s)" % (find.group(1) if find else "none"))
        wh = re.search(r"BUILDER: umbrellawham ok windows=\d+ pmf=(\d+) hist=(\d+)", text)
        check(wh and int(wh.group(1)) == 1 and int(wh.group(2)) >= len(wins) - 1,
              "WHAM drew the PMF and %s histograms" % (wh.group(2) if wh else "no"))
        check("umbrellaexport ok" in text and "umbrellashot ok" in text, "export and shot reported ok")
        # the energy unit (#520): same profile, other unit, without a new WHAM run
        tops = [(u, a, float(v)) for u, a, v in
                re.findall(r"BUILDER: energyunit .* \| (\S+) \| (PMF \([^)]*\)) \| (\S+)", text)]
        check([t[:2] for t in tops] == [("kJ/mol", "PMF (kJ/mol)"), ("Hartree", "PMF (Hartree)")]
              and abs(tops[1][2] * 2625.4996394799 - tops[0][2]) < 2e-3,
              "the PMF follows the energy unit (%s)" % tops)
        try:
            tables = [[l.split(",") for l in open(csv + e).read().splitlines()] for e in ("", ".hartree")]
            k = [t[0].index(n) for t, n in zip(tables, ("pmf_kJ_per_mol", "pmf_hartree"))]
            off = [abs(float(a[k[0]]) / 2625.4996394799 - float(b[k[1]]))
                   for a, b in zip(tables[0][1:], tables[1][1:]) if a[k[0]] and b[k[1]]]
        except (OSError, ValueError, IndexError) as e:
            off = []
        check(off and max(off) < 1e-6, "the CSV in Hartree is the CSV in kJ/mol, converted (%d rows)" % len(off))
        # the time left out of each window (#1503) reaches the CSV
        try:
            head, first = open(csv + ".begin").read().splitlines()[:2]
            left = dict(zip(head.split(","), first.split(","))).get("left_out_ps")
        except (OSError, ValueError):
            left = None
        check(left and float(left) == 2, "the field leaves out 2 ps of each window (%s)" % left)
        check(text.count("BUILDER: umbrellawham failed") == 1, "a time that is no number is refused")
        det = re.search(r"BUILDER: umbrelladetails ok lines=(\d+)", text)
        check(det and int(det.group(1)) > 10, "Details... opened its window (%s lines)"
              % (det.group(1) if det else "no"))
        # the pull page's link opens MD Analysis on the radius of gyration when
        # the run has a trajectory; the fixture's may not, and then it says so
        an = re.search(r"BUILDER: umbrellaanalysis (\w+)", text)
        check(an is not None, "the Radius of gyration link answered (%s)" % (an.group(1) if an else "nothing"))
        if args.clip:
            # docked at the size the layout gives on a 1366x768 screen
            audit = os.path.join(s.state, "clip.txt")
            open(audit, "w").close()
            cdir = os.path.join(args.png if args.png and os.path.isdir(args.png) else png, "clip")
            os.makedirs(cdir, exist_ok=True)
            text, _ = bo.runScript(
                s, display, env, wrappers, ["-context", pull],
                ["wait 6000", "umbrellawham", "umbrellaclip", "wait 500", "shot docked",
                 "umbrellapage", "wait 1000", "shot dockedumb", "quit"],
                png, "clip", {"ECCE_PANEL_MODE": "detail", "ECCE_OPEN_PANEL": "Pull Force",
                              "ECCE_CLIP_AUDIT": audit})
            found = [l for l in open(audit).read().splitlines() if l.strip()]
            for l in found:
                say("  clip: " + l)
            for k in ("docked", "dockedumb"):
                if k in _:
                    shutil.copy(_[k], os.path.join(cdir, k + ".png"))
            check("umbrellaclip done" in text, "the clip audit ran on both pages")
            bad = [l for l in found if l.startswith("FINDING\tPullForce")]
            check(not bad, "nothing clipped on the Pull Force pages at 1366x768: %s" % bad)
        if os.path.exists(csv):
            lines = [l for l in open(csv).read().splitlines() if l and l[0] != "#"]
            head = lines[0].lower()
            check("distance" in head and "pmf" in head and "hist" in head and len(lines) > 20,
                  "the CSV has distance, pmf and histogram columns (%d rows): %s" % (len(lines) - 1, lines[0][:70]))
        else:
            check(False, "the CSV exists")
        check(os.path.exists(shot) and os.path.getsize(shot) > 2000, "the PMF picture was saved")
        if args.png:
            for k in ("page", "details"):
                if k in shots:
                    shutil.copy(shots[k], args.png)
            shutil.copy(shot, os.path.splitext(args.png)[0] + "-plot.png")
        say("screenshots: %s" % shots)

        # --- 4: a window added afterwards (a gap filled) is numbered on ------
        ans = org.ask("umbrellawindows %s 0.04 0.60 0.60 %d %d" % (pull, EQ_STEPS, PROD_STEPS), 600)
        more = [x.strip() for x in ans.split("|")]
        check(more[0].startswith("ok 1") and more[1:] == ["%s-w%02d-eq" % (base, n + 1),
                                                        "%s-w%02d" % (base, n + 1)],
              "a window added later continues the numbering: %s" % ans[:120])
        # --- 5: all windows as one calculation (#1506) -----------------------
        runAll(s, org, display, env, wrappers, args, png, pull, sdir, base, wins, n + 1)
    finally:
        if org:
            org.stop()
        if display:
            display.__exit__(None, None, None)
        s.stop()
    failures = bo.failures
    say("FAILED: " + "; ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
