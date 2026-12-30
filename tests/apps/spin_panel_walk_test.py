#!/usr/bin/env python3
"""Spin Density on the manual's whole route (#1598).

A full ECCE session under Xvfb 1600x1000: Organizer, CH3 built from SMILES in
the Builder, an ECCE-QM unrestricted calculation run on localhost, the Viewer
opened from the Organizer; then MOs panel -> Spin Density -> Compute.  The
controls were laid out in the right place but drawn at an old one over the spin
tables only on this route (not in the standalone Builder tests, nor with a
fixture calculation).  "paneloverlaps" must be 0 after Spin Density and after
Compute; a screenshot of the Surfaces panel is kept on failure.

Same installed tree and isolation as run_tests.py (ECCE_TEST_HOME,
ECCE_TEST_WRAPPERS).  Exit 77 (skip) without an install or Xvfb.
    tests/apps/spin_panel_walk_test.py [--build DIR] [--out DIR]
"""
import os
import tempfile
import signal, sys, time, shutil, subprocess, threading, re, glob

T = os.path.dirname(os.path.abspath(__file__)); SRC = os.path.dirname(os.path.dirname(T))
sys.path.insert(0, T)
import argparse  # noqa: E402
ap = argparse.ArgumentParser()
ap.add_argument("--build"); ap.add_argument("--out")
ARGS = ap.parse_args()
os.environ.setdefault("ECCE_TEST_XDISPLAYS", "150-199")
import apps, isolate, xdisplay  # noqa: E402
INSTALL = apps.INSTALL; WRAPPERS = apps.WRAPPERS
if not os.path.isdir(WRAPPERS) or not apps.installed("builder"):
    print("SKIP: no ecce-builder under %s" % WRAPPERS); sys.exit(77)
if shutil.which("Xvfb") is None:
    print("SKIP: no Xvfb"); sys.exit(77)
_why = apps.installMismatch()
if _why:
    print(_why); sys.exit(77)
STATE = os.path.join(tempfile.mkdtemp(prefix="spinwalk-"), "state")
OUT = os.path.abspath(ARGS.out) if ARGS.out else os.path.join(os.path.dirname(STATE), "out")
BASIS = "def2-SVP"

shutil.rmtree(STATE, ignore_errors=True); os.makedirs(STATE); os.makedirs(OUT, exist_ok=True)
settings = isolate.apply(INSTALL, STATE)
os.environ["ECCE_NO_REAP"] = "1"; os.environ["GTK_THEME"] = "Adwaita"
data = os.path.join(STATE, "data"); L = os.path.join(data, "users", "local")
os.makedirs(L); os.environ["ECCE_LOCAL_DATA"] = data
META = os.path.join(SRC, "tools", "screenshots", "data", "project.ecce-meta")


def folder(*parts):
    d = L
    for p in parts:
        d = os.path.join(d, p); os.makedirs(d, exist_ok=True)
        if not os.path.exists(os.path.join(d, ".ecce-meta")):
            shutil.copy(META, os.path.join(d, ".ecce-meta"))
    return d


URL = lambda p: "file://" + p
CMD = os.path.join(STATE, "org.cmd"); SCR = os.path.join(STATE, "viewer.scr")
CSCR = os.path.join(STATE, "calced.scr"); CED = os.path.join(STATE, "calced.cmd")
os.environ["ECCE_TEST_ORGANIZER"] = CMD
os.environ["ECCE_BUILDER_SCRIPT"] = SCR
os.environ["ECCE_BUILDER_SCRIPT_EACH"] = "1"
os.environ["ECCE_CALCED_SCRIPT"] = CSCR
os.environ["ECCE_TEST_CALCED"] = CED
LOG = os.path.join(STATE, "ecce.log")
REPORT = open(os.path.join(OUT, "report.txt"), "w")
DISP = None; ENV = None; PROC = None; NSESS = 0
RELEASED = set()


def say(*a):
    s = " ".join(str(x) for x in a); print(s, flush=True); REPORT.write(s + "\n"); REPORT.flush()


def logtext():
    try:
        return open(LOG, errors="replace").read()
    except OSError:
        return ""


def xshot(name, wait=1.5):
    time.sleep(wait)
    subprocess.run(["xwd", "-root", "-silent", "-display", DISP, "-out", os.path.join(OUT, name + ".xwd")])
    say("  [shot]", name)


def shooter(stop):
    while not stop.is_set():
        for f in sorted(os.listdir(STATE)):
            if not f.endswith(".ready"):
                continue
            n = f[:-6]
            if n.startswith("hold-"):
                if n[5:].rsplit("-", 1)[0] not in RELEASED:
                    continue
            if n.startswith("V2-"):
                xshot(n)   # the Surfaces panel, kept for a failure
            try:
                os.remove(os.path.join(STATE, f))
            except OSError:
                pass
            open(os.path.join(STATE, n + ".go"), "w").close()
        time.sleep(0.3)


def hook(path, prefix, c, timeout):
    start = len(logtext())
    with open(path, "a") as f:
        f.write(c + "\n")
    pre = prefix + c + ": "
    end = time.time() + timeout
    while time.time() < end:
        for line in logtext()[start:].splitlines():
            if line.startswith(pre):
                out = line[len(pre):]
                say("  %s %s => %s" % (prefix.split("_")[-1], c.replace(L, "~L"), out.replace(L, "~L")[:1500]))
                return out
        time.sleep(0.3)
    say("  hook", c, "=> TIMEOUT"); return None


org = lambda c, timeout=120: hook(CMD, "ECCE_TEST_ORGANIZER: ", c, timeout)
ced = lambda c, timeout=60: hook(CED, "ECCE_TEST_CALCED: ", c, timeout)


def waitlog(pat, start, timeout=240):
    end = time.time() + timeout
    while time.time() < end:
        t = logtext()
        i = t.find(pat, start)
        if i >= 0:
            return i + len(pat)
        time.sleep(0.5)
    say("  TIMEOUT waiting for", pat); return None


def toollines(start, end=None):
    keys = ("BUILDER:", "ECCE_BUILDER_SCRIPT:", "CALCED", "ECCE_CALCED_SCRIPT:", "PLOTSHOT")
    return [l.replace(L, "~L") for l in logtext()[start:end].splitlines() if l.startswith(keys)]


def state(calc):
    try:
        t = open(os.path.join(calc, ".ecce-meta"), errors="replace").read()
    except OSError:
        return "?"
    s = [l.split("\t")[-1].strip() for l in t.splitlines() if "ecce:state" in l]
    return s[-1] if s else "?"


# ---------------------------------------------------------------- sessions
STOPALL = False


def start_ecce():
    global PROC, LOG, NSESS
    NSESS += 1
    LOG = os.path.join(STATE, "ecce-%02d.log" % NSESS)
    for f in (CMD, SCR, CSCR, CED):
        open(f, "w").close()
    ENV["ECCE_SESSION_ID"] = "walk-%d-%02d" % (os.getpid(), NSESS)
    ENV["ECCE_WALK_TAG"] = ENV["ECCE_SESSION_ID"]
    PROC = subprocess.Popen([os.path.join(WRAPPERS, "ecce")], env=ENV, start_new_session=True, stdout=open(LOG, "w"),
                            stderr=subprocess.STDOUT)
    for i in range(150):
        if "ECCE_TEST_ORGANIZER: tabs: " in logtext():
            break
        if i % 10 == 0:
            with open(CMD, "a") as f:
                f.write("tabs\n")
        time.sleep(2)
    time.sleep(5)


def _session_pids():
    """PIDs of my processes carrying this session's ECCE_WALK_TAG (ECCE sets its own ECCE_SESSION_ID)."""
    want = ("ECCE_WALK_TAG=" + ENV.get("ECCE_WALK_TAG", "?")).encode()
    out = []
    for d in os.listdir("/proc"):
        if not d.isdigit() or int(d) == os.getpid():
            continue
        try:
            if os.stat("/proc/" + d).st_uid != os.getuid():
                continue
            if want in open("/proc/%s/environ" % d, "rb").read().split(b"\0"):
                out.append(int(d))
        except OSError:
            pass
    return out


def stop_ecce():
    # The next session finds a gateway that outlived closetools and refuses
    # to start ("ECCE is already running"): end every process of this one.
    subprocess.run([os.path.join(settings["ECCE_HOME"], "bin", "ecce-gateway-stop")], env=ENV, timeout=180)
    for _ in range(30):
        if PROC.poll() is not None and not _session_pids():
            break
        time.sleep(1)
    for sig in (signal.SIGTERM, signal.SIGKILL):
        for p in _session_pids():
            try:
                os.kill(p, sig)
            except OSError:
                pass
        for _ in range(15):
            if not _session_pids():
                break
            time.sleep(1)
    left = _session_pids()
    if left:
        say("  ECCE processes left after the session:", left)
        globals()["STOPALL"] = True
    shutil.copy(LOG, os.path.join(OUT, os.path.basename(LOG)))


def builder_pass1(tag, smiles, shots):
    lines = ["wait 5000", "menustate Add from SMILES...", "smiles " + smiles, "wait 3000"]
    if shots:
        lines += ["shot B1-%s-after-smiles" % tag]
    lines += ["clean", "wait 4000", "coords"]
    if shots:
        lines += ["shot B2-%s-after-clean" % tag, "saveimage %s/structure-%s.png 2 white" % (OUT, tag)]
    lines += ["savemenu", "wait 3000", "savestate", "quit"]
    return lines


def make_calc(tag, smiles, runtype, gui=(), mult=None, shots=True):
    """One calculation, in an ECCE session already running.  Returns (calc, wall, last state)."""
    say("== %s: %s, %s, %s" % (tag, smiles, runtype, " ".join(gui) or "defaults"))
    proj = folder("Spin-" + tag)
    org("select " + URL(proj)); time.sleep(2)
    before = set(os.listdir(proj))
    open(SCR, "w").write("\n".join(builder_pass1(tag, smiles, shots)) + "\n")
    holds = lambda p, n: ["shot hold-%s-%d" % (p, k) for k in range(1, n + 1)]
    lines = ["wait 4000"] + (["shot CE0-%s-editor-new" % tag] if shots else []) + \
        ["info", "code-state", "tool Builder"] + holds("b1" + tag, 10)
    lines += ["wait 3000"]
    if mult:
        lines += ["mult %d" % mult, "wait 1000"]
    lines += ["basis " + BASIS, "wait 1500", "runtype " + runtype, "wait 1500",
              "details theory", "wait 4000"]
    lines += ["gui %s 1" % g for g in gui]
    lines += ["wait 1000", "info", "wait 4000", "shot CE1-%s-theory-details" % tag,
              "guivalue ES.Theory.DFT.XCFunctionals", "guivalue ES.Theory.ECCEQM.BrokenSymmetry",
              "guivalue ES.Theory.ECCEQM.Unrestricted", "close-details", "wait 1500", "info",
              "button save", "wait 4000", "shot CE2-%s-saved" % tag, "info",
              "button launch", "wait 6000", "shot CE3-%s-launch-panel" % tag] + holds("launch" + tag, 30)
    open(CSCR, "w").write("\n".join(lines) + "\n")
    st = len(logtext())
    org("new %s ecceqm_es" % URL(proj)); time.sleep(3)
    new = sorted(set(os.listdir(proj)) - before - {".ecce-meta"}); say("  new calculation:", new)
    if not new:
        say("  NO calculation made"); globals()["STOPALL"] = True; return None, None, None
    calc = os.path.join(proj, new[0])
    if not waitlog("ECCE_CALCED_SCRIPT: tool Builder", st, 15):
        org("select " + URL(calc)); time.sleep(1); org("toolsmenu " + URL(calc))
        org("toolsclick Electronic Structure Editor...")
    q1 = waitlog("ECCE_BUILDER_SCRIPT: quit", st, 300)
    say("  builder pass 1 done:", bool(q1))
    RELEASED.add("b1" + tag)
    if not waitlog("ECCE_CALCED_SCRIPT: shot CE3-%s-launch-panel" % tag, st, 400):
        for l in toollines(st):
            say("   ", l[:400])
        return calc, None, None
    time.sleep(6)
    for w in ("info", "machine", "procs", "threads", "memory", "state"):
        ced("setup launch get " + w)
    for l in toollines(st):
        if l.startswith(("CALCED: guivalue", "CALCED: ES.Theory.ECCEQM", "CALCED: ES.Runtype")) or "FAIL" in l:
            say("   ", l[:300])
    st2 = len(logtext())
    t0 = time.time()
    golog = len(logtext())
    ced("setup launch go", 120)
    if "label=Launch anyway" in logtext()[golog:]:
        say("  the Launch button asks again (run-time warning): Launch anyway")
        ced("setup launch go", 120)
    RELEASED.add("launch" + tag)
    last = None
    ready_since = time.time()
    while time.time() - t0 < 2 * 3600:
        s = state(calc)
        if s != last:
            say("  %6.0f s state %s" % (time.time() - t0, s)); last = s
        if s.lower() in ("complete", "completed") and time.time() - t0 > 20:
            break
        # Any other end state (Unsuccessful, Failed, Killed, ...) stops the walk at once.
        if s.lower() not in ("ready", "created", "submitted", "pending", "queued", "running", "") and time.time() - t0 > 20:
            say("  ended %s: not Complete" % s); globals()["STOPALL"] = True
            break
        if s.lower() != "ready":
            ready_since = None
        elif ready_since is not None and time.time() - ready_since > 180:
            say("  still Ready 180 s after Launch: not launched"); globals()["STOPALL"] = True
            break
        time.sleep(3)
    wall = time.time() - t0
    say("  WALL %s launch->%s %.0f s" % (tag, last, wall))
    ced("setup results")
    for l in logtext()[st2:].splitlines():
        if "FAIL" in l or "rror" in l:
            say("   !", l[:300])
    org("closetools", 30); time.sleep(4)
    d = org("dialoginfo", 20)
    if d and d.startswith("modal"):
        org("answer no", 20); time.sleep(3)
    return calc, wall, last


def viewer(tag, calc, lines, timeout=600):
    open(SCR, "w").write("\n".join(lines + ["wait 1500", "quit"]) + "\n")
    st = len(logtext())
    org("select " + URL(calc)); time.sleep(2)
    org("toolsmenu " + URL(calc))
    org("toolsclick Viewer...")
    waitlog("ECCE_BUILDER_SCRIPT: quit", st, timeout)
    for l in toollines(st):
        if not l.startswith("BUILDER: atom ") or "coords" in l:
            say("   ", l[:500])
    org("closetools", 30); time.sleep(4)


def spin_walk(tag, calc):
    say("== V %s Viewer: Surfaces panel, Spin Density" % tag)
    lines = ["wait 8000", "background 1 1 1", "coords", "panel MOs", "wait 5000", "paneloverlaps",
             "mofield Spin Density", "wait 1500", "paneloverlaps", "mopanel compute", "wait 5000",
             "paneloverlaps", "shot V2-%s-surfaces-panel" % tag]
    viewer(tag, calc, lines)


def session(fn, *a, **k):
    if STOPALL:
        say("  skipped after an earlier failure:", getattr(fn, "__name__", fn), a)
        return None
    start_ecce()
    try:
        return fn(*a, **k)
    except Exception:
        import traceback; say("EXCEPTION", traceback.format_exc())
    finally:
        stop_ecce()
        time.sleep(5)


BS = "ES.Theory.ECCEQM.BrokenSymmetry"
UHF = "ES.Theory.ECCEQM.Unrestricted"


def do_ch3(tag, gui):
    calc, wall, last = make_calc(tag, "[CH3]", "Geometry", gui, mult=2, shots=True)
    if last and last.lower() == "complete":
        spin_walk(tag, calc)


OVERLAPS = re.compile(r"BUILDER: paneloverlaps (\d+) pane (\S+) content (\d+) in (.*)")


def run():
    global DISP, ENV
    with xdisplay.Display(screen="1600x1000x24") as d:
        ENV = d.env(); DISP = ENV["DISPLAY"]; say("display", DISP)
        wm = subprocess.Popen([sys.executable, os.path.join(T, "small_wm.py")], env=ENV)
        stop = threading.Event(); th = threading.Thread(target=shooter, args=(stop,), daemon=True); th.start()
        try:
            session(do_ch3, "B2", [UHF])
        except Exception:
            import traceback; say("EXCEPTION", traceback.format_exc())
        finally:
            stop.set()
            wm.terminate()
        return check()


def check():
    """paneloverlaps after MOs, Spin Density and Compute: all 0; else keep the Surfaces panel picture."""
    got = []
    for f in sorted(glob.glob(os.path.join(STATE, "ecce-*.log"))):
        got += OVERLAPS.findall(open(f, errors="replace").read())
    say("paneloverlaps MOs / Spin Density / Compute:", [g[0] for g in got])
    bad = []
    if len(got) != 3:
        bad.append("%d paneloverlaps measurements, wanted 3" % len(got))
    for (n, pane, content, where), step in zip(got, ("MOs", "Spin Density", "Compute")):
        if n != "0" and step != "MOs":
            bad.append("%s: paneloverlaps %s (pane %s, content %s) in %s" % (step, n, pane, content, where[:200]))
    if STOPALL:
        bad.append("the walk stopped before the Viewer (see the report)")
    for b in bad:
        say("FAIL:", b)
    if bad:
        say("report and logs in", OUT, "and", STATE)
    return 1 if bad else 0


sys.exit(run())
