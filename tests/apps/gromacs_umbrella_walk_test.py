#!/usr/bin/env python3
"""GROMACS umbrella sampling walked end to end, as a student does it.

Na+ and Cl- in TIP3P water through a GROMACS study: Prepare (pdb2gmx,
editconf, solvate), Optimize, Equilibrate and a Dynamics pull, each launched
through the real Launch path; then the Builder's Pull Force panel finds the
windows and makes `<pull>-windows` (Run all windows), which is launched; then
Run WHAM draws the PMF, and the MD Analysis panel runs energy, density, RMSD
and RDF on the pull run.  Numbers are set beside GROMACS' own (gmx energy,
gmx wham), and the time each GUI command took is printed.

    tests/apps/gromacs_umbrella_walk_test.py [--build DIR] [--out DIR]

--out (or $ECCE_WALK_OUT; else a new folder in $TMPDIR) keeps the screenshots
and the logs.  Exit 77 without gmx, Xvfb or
the binaries.  Short runs: minutes on four threads.
"""
import argparse
import glob
import os
import re
import shutil
import subprocess
import sys
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tests", "launch"))

import builder_overlay_test as bo  # noqa: E402
import harness  # noqa: E402
from harness import say  # noqa: E402

check = bo.check
PAIR = ("REMARK Na+ Cl- at contact\n"
        "ATOM      1 NA    NA      1       0.000   0.000   0.000  1.00  0.00          NA\n"
        "ATOM      2 CL    CL      2       2.800   0.000   0.000  1.00  0.00          CL\n"
        "END\n")
SLOW = 10.0      # s: a GUI command that takes longer is reported
# what a student picks on the MD Analysis page for each analysis
SETS = {"energy": [], "density": ["gmxa set group residue:SOL"],
        "rms": ["gmxa set group residue:SOL"],   # the fit needs three atoms or more
        "rdf": ["gmxa set ref residue:NA", "gmxa set sel residue:SOL & element:O"]}


def where(u):
    return u[len("file://"):].rstrip("/")


def timed(s, display, env, wrappers, argv, lines, png, prefix, extra):
    """bo.runScript, and the time from each script command to the next one,
    less its own wait: a slow command is named."""
    log = os.path.join(s.state, prefix, "builder.log")
    seen, stop = [], threading.Event()

    def watch():
        done = 0
        while not stop.is_set():
            try:
                with open(log, errors="replace") as h:
                    text = h.read()
            except OSError:
                text = ""
            for l in text[done:].splitlines(keepends=True):
                if not l.endswith("\n"):
                    break
                done += len(l)
                if l.startswith("ECCE_BUILDER_SCRIPT: "):
                    seen.append((time.time(), l.strip().split(": ", 1)[1]))
            time.sleep(0.1)
    t = threading.Thread(target=watch, daemon=True)
    t.start()
    t0 = time.time()
    try:
        text, shots = bo.runScript(s, display, env, wrappers, argv, lines, png, prefix, extra)
    finally:
        stop.set()
        t.join()
    slow = []
    for (a, cmd), (b, _) in zip(seen, seen[1:]):
        m = re.match(r"wait (\d+)", cmd)
        spent = b - a - (int(m.group(1)) / 1000.0 if m else 0)
        if cmd.startswith("shot"):
            continue
        if spent > SLOW:
            slow.append("%s %.1f s" % (cmd, spent))
    say("  [%s] %.0f s in all; slower than %g s: %s" % (prefix, time.time() - t0, SLOW,
                                                        ", ".join(slow) or "none"))
    return text, shots, slow


def gmx_energy(gmx, edr, term):
    """The average of one term, as gmx energy prints it."""
    r = subprocess.run([gmx, "energy", "-f", edr, "-o", edr + "-" + term + ".xvg"],
                       input=(term + "\n\n").encode(), stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT, timeout=120)
    m = re.search(r"^%s\s+(-?[\d.e+-]+)" % re.escape(term), r.stdout.decode(errors="replace"), re.M)
    return float(m.group(1)) if m else None


def launch(s, url, what, seconds=1800):
    t0 = time.time()
    rc, out = s.launch(url)
    check(rc == 0, "%s: Launch accepted it: %s" % (what, re.sub(r"\s+", " ", out.strip())[-160:]))
    state = s.waitState(url, seconds)
    check(state in ("completed", "loaded"), "%s ran to %s in %.0f s %s"
          % (what, state, time.time() - t0, "" if state in ("completed", "loaded")
             else s.reason_of(url)))
    return state in ("completed", "loaded")


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", default=os.environ.get("ECCE_TEST_BUILD", "build-cmake"))
    ap.add_argument("--out")
    ap.add_argument("--keep", action="store_true")
    args = ap.parse_args()
    build = os.path.abspath(args.build)
    gmx = shutil.which("gmx")
    if not gmx:
        harness.skip("gmx is not installed")
    for tool in ("Xvfb", "import"):
        if not shutil.which(tool):
            harness.skip("%s is not installed" % tool)
    harness.prerequisites(build, ())
    for exe in bo.GUI:
        if not os.access(os.path.join(build, exe), os.X_OK):
            harness.skip("%s is not built in %s" % (exe, build))
    import xdisplay
    r = subprocess.run([gmx, "--version"], stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    say("gmx: " + (re.findall(r"GROMACS version:\s*(\S+)", r.stdout.decode()) or ["?"])[0])

    s = harness.Session(build, "umbwalk", {"GROMACS": gmx}, local=True, keep=args.keep)
    # kept after the run, for the screenshots; printed at the end
    import tempfile
    args.out = args.out or os.environ.get("ECCE_WALK_OUT") or tempfile.mkdtemp(prefix="umbrella-walk-")
    png = args.out
    os.makedirs(png, exist_ok=True)
    for exe in bo.GUI:
        harness.link(os.path.join(build, exe), os.path.join(s.home, "bin", exe))
    harness.link(os.path.join(REPO, "scripts", "ecce_umbrella.py"),
                 os.path.join(s.home, "bin", "ecce-umbrella"))
    harness.link(os.path.join(build, "mdanalysis"), os.path.join(s.home, "bin", "mdanalysis"))
    #  WHAM is ecce-numerics, found beside ecce-umbrella: outside ctest no
    #  ECCE_NUMERICS points at the build's.
    harness.link(os.path.join(build, "ecce-numerics"), os.path.join(s.home, "bin", "ecce-numerics"))
    harness.link(os.path.join(REPO, "scripts", "ecce_gmxanalysis.py"),
                 os.path.join(s.home, "bin", "ecce-gmxanalysis"))
    gw = os.path.join(REPO, "packaging", "gateway")
    for name in os.listdir(gw):
        if name.startswith("ecce-"):
            harness.link(os.path.join(gw, name), os.path.join(s.home, "bin", name))
    wrappers = os.path.join(s.state, "wrappers")
    shutil.rmtree(wrappers, ignore_errors=True)
    shutil.copytree(os.path.join(build, "wrappers"), wrappers)
    for entry in os.listdir(wrappers):
        os.chmod(os.path.join(wrappers, entry), 0o755)
    slow = []
    display = None
    try:
        s.registerMachine("localhost", "Shell", {"GROMACS": gmx})
        if not check(s.services(True), "services came up"):
            return 1
        pdb = os.path.join(s.state, "nacl.pdb")
        with open(pdb, "w") as h:
            h.write(PAIR)
        # --- Prepare, Optimize, Equilibrate, Dynamics (the pull) -------------
        rc, out = s.driver("gromacsprepstudy", s.userUrl(), "nacl", pdb, "ff=amber99sb-ildn",
                           "water=tip3p", "box=cubic", "dist=1.5", "conc=0",
                           "equilibrate", "dynamics")
        urls = [l.strip() for l in out.splitlines() if l.startswith("file://")]
        if not check(rc == 0 and len(urls) == 5, "a study with Prepare, Optimize, Equilibrate"
                     " and Dynamics: %s" % out.strip()[-300:]):
            return 1
        study, prep, opt, equil, pull = [u.rstrip("/") + "/" for u in urls]
        rundirs = {}
        for name, u in (("prepare", prep), ("optimize", opt), ("equilibrate", equil),
                        ("pull", pull)):
            rundirs[name] = os.path.join(s.state, "run-" + name)
            s.driver("mdsetup", u, "localhost", rundirs[name], s.user(), "queue=normal", "procs=4")
        rc, out = s.driver("mdpull", pull, "0.01", "6000")
        check(rc == 0, "the pull settings are stored (Na, Cl, rate 0.01 nm/ps, k 6000)")
        mdp = os.path.join(where(pull), "Inputs", "gromacs.mdp")
        text = open(mdp).read()
        # 100 ps, frames every 0.5 ps: what the Files page's "Write trajectory" gives
        text = re.sub(r"^nsteps\s*=.*$", "nsteps = 50000", text, flags=re.M)
        text = re.sub(r"^nstxout-compressed\s*=.*$", "", text, flags=re.M) + \
            "nstxout-compressed = 250\n"
        open(mdp, "w").write(text)
        for u in (prep, opt, equil):
            m = re.search(r"^nsteps\s*=\s*(\S+)", open(os.path.join(where(u), "Inputs",
                          "gromacs.mdp")).read(), re.M) if u != prep else None
            say("  %s: nsteps %s" % (u.rstrip("/").rsplit("/", 1)[-1], m.group(1) if m else "-"))
        ok = launch(s, prep, "Prepare")
        if ok:
            top = glob.glob(os.path.join(where(prep), "Outputs", "*.gmxtop"))
            mols = open(top[0]).read().split("[ molecules ]")[-1].split() if top else []
            say("  molecules: %s" % " ".join(mols))
            # Merge chains (the default) makes the two ions one molecule "Ion"
            gro = glob.glob(os.path.join(where(prep), "Outputs", "*.gro"))
            res = [l[5:10].strip() for l in open(gro[0]).read().splitlines()[2:-1]] if gro else []
            say("  residues: NA %d, CL %d, SOL %d" % (res.count("NA"), res.count("CL"),
                                                     res.count("SOL") // 3))
            check("SOL" in mols and res.count("NA") == 1 and res.count("CL") == 1,
                  "Prepare: one Na+, one Cl- and water")
        ok = ok and launch(s, opt, "Optimize")
        ok = ok and launch(s, equil, "Equilibrate")
        ok = ok and launch(s, pull, "Dynamics (pull)", 3600)
        for name in ("optimize", "equilibrate", "pull"):
            edr = sorted(glob.glob(os.path.join(rundirs[name], "**", "*.edr"), recursive=True))
            if edr:
                say("  %s gmx energy: Potential %s, Temperature %s, Density %s" % (
                    name, gmx_energy(gmx, edr[-1], "Potential"),
                    gmx_energy(gmx, edr[-1], "Temperature") if name != "optimize" else "-",
                    gmx_energy(gmx, edr[-1], "Density") if name != "optimize" else "-"))
        props = sorted(os.listdir(os.path.join(where(pull), "Props"))) \
            if os.path.isdir(os.path.join(where(pull), "Props")) else []
        say("  pull properties: %s" % " ".join(props))
        for key in ("MDPEAVG", "MDTEMPAVG"):
            p = os.path.join(where(pull), "Props", key)
            if os.path.exists(p):
                say("  ECCE %s: %s" % (key, re.sub(r"<[^>]*>|\s+", " ", open(p).read())[-120:]))
        if not ok:
            return 1
        check("PULLDIST" in props and "PULLFORCE" in props, "the pull run has Pull Force")
        px = glob.glob(os.path.join(rundirs["pull"], "**", "pullx.xvg"), recursive=True)
        if px:
            rows = [l.split() for l in open(px[0]) if l[:1] not in "#@" and l.strip()]
            say("  gmx pullx.xvg: %d rows, distance %s -> %s nm" % (len(rows), rows[0][1], rows[-1][1]))

        display = xdisplay.Display(screen="1500x1000x24").__enter__()
        env = s.env({"DISPLAY": display.name, "GTK_THEME": "Adwaita",
                     "PATH": wrappers + os.pathsep + s.env()["PATH"]})
        panel = {"ECCE_PANEL_MODE": "detail", "ECCE_OPEN_PANEL": "Pull Force"}

        # --- the windows ------------------------------------------------------
        text, shots, sl = timed(s, display, env, wrappers, ["-context", pull],
                                ["wait 6000", "shot pull", "umbrellapage", "umbrellafind 0.05 0.25 1.1",
                                 "wait 500", "shot windows", "umbrellarunall 1000 5000", "umbrellaruns",
                                 "wait 500", "shot runall", "quit"], png, "w1-windows", panel)
        slow += sl
        say("  " + "\n  ".join(l for l in text.splitlines() if l.startswith("BUILDER: umbrella")))
        m = re.search(r"BUILDER: umbrellafind ok windows=(\d+)", text)
        check(m and int(m.group(1)) >= 6, "Find windows listed windows: %s" % (m.group(1) if m else "none"))
        runs = re.findall(r"BUILDER: umbrellaruns (.*)", text)
        made = len(runs[-1].split(" | ")) if runs else 0
        check(m and made == int(m.group(1)), "Run all windows made the %s windows Find windows "
              "listed, over the same range: %d" % (m.group(1) if m else "?", made))
        cands = [d for d in glob.glob(os.path.join(where(study), "*-windows*")) if os.path.isdir(d)]
        if not check(cands, "Run all windows made <pull>-windows: %s" % cands):
            return 1
        win = "file://" + cands[0] + "/"
        rundirs["windows"] = os.path.join(s.state, "run-windows")
        s.driver("mdsetup", win, "localhost", rundirs["windows"], s.user(), "queue=normal", "procs=4")
        if not launch(s, win, "%s (all windows in one job)" % os.path.basename(cands[0]), 5400):
            say("  " + s.run_log(win)[-1500:] if hasattr(s, "run_log") else "")
            return 1
        say("  WINDOWSTATE: %s" % open(os.path.join(cands[0], "Props", "WINDOWSTATE")).read()[:600]
            if os.path.exists(os.path.join(cands[0], "Props", "WINDOWSTATE")) else "  no WINDOWSTATE")

        # --- WHAM -------------------------------------------------------------
        csv = os.path.join(png, "pmf.csv")
        text, shots, sl = timed(s, display, env, wrappers, ["-context", pull],
                                ["wait 6000", "umbrellapage", "umbrellaruns", "umbrellawham",
                                 "umbrellastate", "umbrellaexport " + csv,
                                 "umbrellashot %s 900 600" % os.path.join(png, "pmf-plot.png"),
                                 "wait 1000", "shot wham", "quit"], png, "w2-wham", panel)
        slow += sl
        say("  " + "\n  ".join(l[:600] for l in text.splitlines() if l.startswith("BUILDER: umbrella")))
        check(re.search(r"BUILDER: umbrellawham ok windows=\d+ pmf=1", text),
              "Run WHAM drew the PMF")
        outs = os.path.join(cands[0], "Outputs")
        tprs = sorted(glob.glob(os.path.join(outs, "w*_topol.tpr")))
        pfs = sorted(glob.glob(os.path.join(outs, "w*_pullf.xvg")))
        if tprs and len(tprs) == len(pfs):
            work = os.path.join(s.state, "gmxwham")
            os.makedirs(work, exist_ok=True)
            open(os.path.join(work, "tpr.dat"), "w").write("\n".join(tprs) + "\n")
            open(os.path.join(work, "pullf.dat"), "w").write("\n".join(pfs) + "\n")
            subprocess.run([gmx, "wham", "-it", "tpr.dat", "-if", "pullf.dat", "-o", "profile.xvg",
                            "-hist", "hist.xvg", "-unit", "kJ", "-b", "0", "-temp", "300",
                            "-zprof0", "1.0"], cwd=work, stdout=subprocess.DEVNULL,
                           stderr=subprocess.STDOUT, timeout=600)
            prof = [l.split() for l in open(os.path.join(work, "profile.xvg"))
                    if l[:1] not in "#@" and l.strip()] if os.path.exists(
                        os.path.join(work, "profile.xvg")) else []
            if prof:
                lo = min(prof, key=lambda p: float(p[1]))
                say("  gmx wham: %d points, %.3f-%.3f nm, lowest %.2f kJ/mol at %.3f nm" % (
                    len(prof), float(prof[0][0]), float(prof[-1][0]), float(lo[1]), float(lo[0])))
        if os.path.exists(csv):
            rows = [l.strip().split(",") for l in open(csv) if l[:1].isdigit()]
            pts = [(float(a[0]), float(a[1])) for a in rows if len(a) > 1 and a[1]]
            if pts:
                lo = min(pts, key=lambda p: p[1])
                say("  ECCE WHAM (csv): %d points, %.3f-%.3f nm, lowest %.2f at %.3f nm" % (
                    len(pts), pts[0][0], pts[-1][0], lo[1], lo[0]))

        # --- MD Analysis on the pull run ---------------------------------------
        lines = ["wait 6000", "gmxa wait", "gmxa state"]
        for kind in ("energy", "density", "rms", "rdf"):
            lines += ["gmxa analysis " + kind] + SETS[kind] + ["gmxa run", "gmxa wait", "gmxa state",
                      "gmxa dump " + os.path.join(png, "gmxa-%s.txt" % kind), "wait 500",
                      "shot " + kind]
        text, shots, sl = timed(s, display, env, wrappers, ["-context", pull], lines + ["quit"],
                                png, "w3-analysis", {"ECCE_PANEL_MODE": "detail",
                                                     "ECCE_OPEN_PANEL": "MD Analysis"})
        slow += sl
        states = [l for l in text.splitlines() if l.startswith("BUILDER: gmxa ")]
        say("  " + "\n  ".join(l[:900] for l in states))
        for kind in ("energy", "density", "rms", "rdf"):
            d = os.path.join(png, "gmxa-%s.txt" % kind)
            body = open(d).read() if os.path.exists(d) else ""
            say("  gmxa dump %s: %d lines; head: %s" % (kind, len(body.splitlines()),
                                                      " / ".join(body.splitlines()[:4])[:300]))
            # one line per curve: "name|x y;x y;..."
            check(any(";" in l for l in body.splitlines() if not l.startswith("#")),
                  "MD Analysis %s has data" % kind)
        tpr = glob.glob(os.path.join(rundirs["pull"], "**", "*.tpr"), recursive=True)
        xtc = glob.glob(os.path.join(rundirs["pull"], "**", "*.xtc"), recursive=True)
        if tpr and xtc:
            out = os.path.join(s.state, "gmx-rdf.xvg")
            subprocess.run([gmx, "rdf", "-f", xtc[0], "-s", tpr[0], "-o", out, "-ref", "resname NA",
                            "-sel", "resname SOL and name OW"], stdout=subprocess.DEVNULL,
                           stderr=subprocess.STDOUT, timeout=300)
            g = [l.split() for l in open(out) if l[:1] not in "#@" and l.strip()] \
                if os.path.exists(out) else []
            if g:
                top = max(g, key=lambda p: float(p[1]))
                say("  gmx rdf Na-OW: highest g(r) %.2f at %.3f nm" % (float(top[1]), float(top[0])))
        text, _, sl = timed(s, display, env, wrappers, ["-context", study],
                            ["wait 6000", "shot study", "quit"], png, "w4-study", {})
        check(not slow, "no GUI command took over %g s: %s" % (SLOW, slow))
    finally:
        if display is not None:
            display.__exit__(None, None, None)
        s.stop()
        if args.out:
            for f in glob.glob(os.path.join(s.state, "*", "builder.log")):
                shutil.copy(f, os.path.join(args.out, os.path.basename(os.path.dirname(f)) + ".log"))
    say("screenshots and logs in " + args.out)
    print("FAILED" if bo.failures else "OK")
    return 1 if bo.failures else 0


if __name__ == "__main__":
    sys.exit(main())
