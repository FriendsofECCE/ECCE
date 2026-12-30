#!/usr/bin/env python3
"""Opening and closing tool tabs puts no half-swapped window on screen (#1210).

    tests/apps/tab_change_frames_test.py      own Xvfb and services

The hand check saw the main window pass through states such as the new
tab's menu bar over the old page, or the old page without its tab strip,
before the change settled.  The whole main window (menu bar, tab strip,
page) is sampled from outside every ~10 ms while tabs open and close.
Each sampled row of an intermediate state is compared with the picture
before and after: a state with rows of both (half one picture, half the
other) or one that differs from both in more than a tenth of its pixels
(an empty or half-built page) is a flash.  A few rows that differ in a
few pixels (the Organizer's grid repainting, a tool filling one field
after it is drawn) are not.  Without a window manager
on Xvfb what the X server holds for the window is what a compositor
without frame sync (ECCE turns it off, #1249) shows.
"""

import os
import re
import shutil
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps          # noqa: E402
import isolate       # noqa: E402
import screenframes  # noqa: E402
import xdisplay      # noqa: E402

SKIP = 77
PROJECT_META = os.path.join(HERE, "..", "..", "tools", "screenshots", "data",
                            "project.ecce-meta")
CALC = os.path.join(HERE, "..", "..", "data", "client", "examples", "organic",
                    "substitution-vs-elimination", "ecceqm-f_etcl_sn2_irc",
                    "stored", "f_etcl_sn2_irc")
# Share of the window's pixels a state may differ from the nearer of the
# two pictures: the Organizer page repaints (0 %) and a tool's last fields
# filling in (up to 6 %) stay under it, the empty page a new tab showed
# before its tool was filled (30-85 %) does not.  Mixed: at least this
# share of the rows that change shows the old picture while as many show
# the new one.
NEITHER = 0.10
MIXED = 0.05
failures = []


def check(ok, what, detail=""):
    print("  %s %s" % ("ok  " if ok else "FAIL", what), flush=True)
    if not ok:
        failures.append(what)
        if detail:
            print("\n".join("      | " + l[-300:]
                            for l in detail.splitlines()[-15:]))


def hostRect(name):
    """Root position and size of the main window ("ECCE Organizer ...")."""
    tree = subprocess.run(["xwininfo", "-display", name, "-root", "-children"],
                          stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                          timeout=20).stdout.decode("utf-8", "replace")
    for line in tree.splitlines():
        m = re.match(r'\s*(0x[0-9a-f]+) "(ECCE Organizer[^"]*)"', line)
        if not m:
            continue
        info = subprocess.run(["xwininfo", "-display", name, "-id", m.group(1)],
                              stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                              timeout=20).stdout.decode("utf-8", "replace")
        v = {k: int(n) for k, n in re.findall(
            r"(Absolute upper-left X|Absolute upper-left Y|Width|Height):\s+(-?\d+)",
            info)}
        if "IsViewable" not in info:
            continue
        return (v["Absolute upper-left X"], v["Absolute upper-left Y"],
                v["Width"], v["Height"])
    return None


def flashes(rows, states):
    """The intermediate states that are half-swapped or half-drawn, as
    "old/new/neither of changing/total pixels% xsamples"."""
    out = []
    if len(states) < 2:
        return out
    first, last = states[0][0], states[-1][0]
    for (old, new, neither, changing, total, count), st in zip(rows,
                                                               states[1:-1]):
        mixed = changing and old >= MIXED * changing and new >= MIXED * changing
        d = min(screenframes.difference(st[0], first),
                screenframes.difference(st[0], last))
        if mixed or d > NEITHER:
            out.append("%d/%d/%d of %d/%d %.0f%% x%d"
                       % (old, new, neither, changing, total, 100 * d, count))
    return out


def main():
    if not os.path.exists(os.path.join(apps.WRAPPERS, "ecce-organizer")):
        print("SKIP: no ecce-organizer under %s" % apps.WRAPPERS)
        return SKIP
    if not shutil.which("Xvfb") or not shutil.which("xwininfo"):
        print("SKIP: no Xvfb or xwininfo")
        return SKIP
    try:
        settings = isolate.apply(apps.INSTALL)
    except isolate.IsolationError as exc:
        print("refusing to run: %s" % exc)
        return 1
    print(isolate.describe(settings), flush=True)
    os.environ["ECCE_NO_REAP"] = "1"
    os.environ["GTK_THEME"] = "Adwaita"
    os.environ.pop("DISPLAY", None)
    home = os.environ.get("ECCE_REALUSERHOME")
    work = tempfile.mkdtemp(prefix="tabframes-", dir=home)
    data = os.path.join(work, "data")
    project = os.path.join(data, "users", "local", "p")
    os.makedirs(project)
    shutil.copy(PROJECT_META, os.path.join(project, ".ecce-meta"))
    calc = os.path.join(project, "f_etcl_sn2_irc")
    shutil.copytree(CALC, calc, symlinks=True)
    url = "file://" + calc
    prefs = os.path.join(home, ".ECCE", "EcceGlobal")
    os.makedirs(os.path.dirname(prefs), exist_ok=True)
    keep = [l for l in open(prefs)] if os.path.exists(prefs) else []
    keep = [l for l in keep if not l.startswith("WindowsAndTabs.")]
    open(prefs, "w").write("".join(keep) + "WindowsAndTabs.Layout:\tnormal\n")
    os.environ["ECCE_LOCAL_DATA"] = data
    os.environ["ECCE_ONE_PROCESS"] = "1"
    cmds = os.path.join(work, "frames.commands")
    open(cmds, "w").close()
    results = []

    def send(line, wait):
        with open(cmds, "a") as f:
            f.write(line + "\n")
        time.sleep(wait)

    # (what, command, seconds to sample)
    cases = (("open Viewer", "start CalculationViewer " + url, 20),
             ("close Viewer onto Organizer", "tabclose 1", 6),
             ("open Editor", "start CalculationEditor " + url, 15),
             ("open Viewer over Editor", "start CalculationViewer " + url, 20),
             ("close Viewer onto Editor", "tabclose 2", 6),
             ("close Editor onto Organizer", "tabclose 1", 6))

    def drive(display):
        time.sleep(15)
        send("tabs", 2)
        rect = None
        for _ in range(10):
            rect = hostRect(display.name)
            if rect:
                break
            time.sleep(3)
        print("main window: %s" % (rect,), flush=True)
        if not rect:
            return
        for what, command, wait in cases:
            sampler = screenframes.Sampler(display.name, rect).start()
            time.sleep(0.5)
            t0 = time.time()
            send(command, wait)
            states = screenframes.since(sampler.stop(), t0)
            rows = screenframes.rowStates(states, rect[2])
            results.append((what, len(states), flashes(rows, states)))
            print("timeline %s: %s" % (what, screenframes.timeline(states, t0)[:1500]),
                  flush=True)
        send("tabs", 2)

    with xdisplay.Display() as display:
        subprocess.run([os.path.join(apps.INSTALL, "bin", "ecce-gateway-start")],
                       env=display.env(), timeout=180)
        try:
            result = apps.run(display, "organizer", windowTimeout=60, settle=10,
                              env={"ECCE_TEST_ORGANIZER": cmds}, inspect=drive)
        finally:
            env = dict(display.env())
            env.pop("ECCE_NO_REAP", None)
            subprocess.run([os.path.join(apps.INSTALL, "bin", "ecce-gateway-stop")],
                           env=env, timeout=120)
    log = result.log or ""
    died = re.search(r"Segmentation fault|SIGSEGV|SIGABRT|Aborted|"
                     r"terminate called", log)
    check(not result.crashed and not died
          and result.returncode not in (-6, -11),
          "the Organizer did not crash (returncode %s)" % result.returncode,
          log[-2000:])
    for l in log.splitlines():
        if "ECCE_TEST_ORGANIZER: tabs" in l:
            print("  | " + l)
    check(len(results) == len(cases), "every case was sampled (%d of %d)"
          % (len(results), len(cases)), log[-3000:])
    # Last, so the summary is in the tail an offload run shows.
    for what, n, bad in results:
        print("frames %-28s %3d states, %d flashes %s"
              % (what + ":", n, len(bad), " ".join(bad)[:300]))
        check(not bad, "%s: no half-swapped or half-drawn state" % what)
    shutil.rmtree(work, ignore_errors=True)
    print("FAILED: " + ", ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
