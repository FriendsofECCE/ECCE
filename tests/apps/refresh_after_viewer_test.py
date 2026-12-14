#!/usr/bin/env python3
"""Organizer details pane after a Viewer tab closes (#1237), headless.

One-process mode: a Viewer opens on one stored ECCE-QM calculation, its tab
is closed, then another calculation is selected. By hand the desk then
stayed empty until the window lost and regained focus. A second scenario opens a Viewer and a Calculation Editor and closes both. Each
step answers `desk` (shown, notebook selection, hidden windows in the chain),
`refreshtimes` (the pane's last refresh timing and its formula field) and
`paintlog` (the windows painted on the main window since `paintlog on`).

The tools really start: `tabs` must list them and `desk` count their pages
before anything is closed, or the checks after a close test the Organizer
alone (#1350). SKIP only where the X server has no GLX for the Viewer.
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

import apps       # noqa: E402
import isolate    # noqa: E402
import xdisplay   # noqa: E402

SKIP = 77
PROJECT_META = os.path.join(HERE, "..", "..", "tools", "screenshots", "data",
                            "project.ecce-meta")
LIF = os.path.join(HERE, "..", "..", "data", "client", "examples", "genchem",
                   "molecular-orbitals-of-diatomics", "ecceqm-LiF", "stored", "LiF")
failures = []


def check(ok, what, log=""):
    print("  %s %s" % ("ok  " if ok else "FAIL", what), flush=True)
    if not ok:
        failures.append(what)
        print("\n".join("      | " + l[-300:] for l in log.splitlines()[-15:]))


def main():
    if not os.path.exists(os.path.join(apps.WRAPPERS, "ecce-organizer")):
        print("SKIP: no ecce-organizer under %s" % apps.WRAPPERS)
        return SKIP
    if not shutil.which("Xvfb"):
        print("SKIP: no Xvfb")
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
    work = tempfile.mkdtemp(prefix="refreshviewer-",
                            dir=os.environ.get("ECCE_REALUSERHOME"))
    data = os.path.join(work, "data")
    project = os.path.join(data, "users", "local", "p")
    os.makedirs(project)
    shutil.copy(PROJECT_META, os.path.join(project, ".ecce-meta"))
    for name in ("LiF-1", "LiF-1-1"):
        shutil.copytree(LIF, os.path.join(project, name), symlinks=True)
    a = "file://" + os.path.join(project, "LiF-1-1")
    b = "file://" + os.path.join(project, "LiF-1")
    os.environ["ECCE_LOCAL_DATA"] = data
    os.environ["ECCE_TIMING"] = "1"
    os.environ["ECCE_ONE_PROCESS"] = "1"
    cmds = os.path.join(work, "refresh.commands")
    open(cmds, "w").write("")

    def send(line, wait):
        with open(cmds, "a") as f:
            f.write(line + "\n")
        time.sleep(wait)

    def drive(_display):
        time.sleep(15)
        send("select " + b, 3)
        send("refreshtimes", 2)
        send("select " + a, 3)
        send("start CalculationViewer " + a, 25)
        send("tabs", 2)
        send("desk", 2)
        send("tabclose 1", 4)
        send("tabs", 2)
        send("desk", 2)
        send("paintlog on", 1)
        send("select " + b, 4)
        send("refreshtimes", 2)
        send("desk", 2)
        send("paintlog", 2)
        # Two tools, closed last-first and then the other: the desk is back
        # on screen once the last one has closed, and the pane refreshes.
        send("select " + a, 3)
        send("start CalculationViewer " + a, 25)
        send("start CalculationEditor " + a, 25)
        send("tabs", 2)
        send("desk", 2)
        send("tabclose 2", 4)
        send("desk", 2)
        send("tabclose 1", 4)
        send("desk", 2)
        send("select " + b, 4)
        send("refreshtimes", 2)
        send("desk", 2)

    with xdisplay.Display() as display:
        if display.hasGL() is False:
            print("SKIP: no GLX on the test display, so no Viewer can start")
            return SKIP
        subprocess.run([os.path.join(apps.INSTALL, "bin", "ecce-gateway-start")],
                       env=display.env(), timeout=180)
        try:
            result = apps.run(display, "organizer", windowTimeout=60, settle=10,
                              env={"ECCE_TEST_ORGANIZER": cmds}, inspect=drive)
        finally:
            # ECCE_NO_REAP would keep ecce-gateway-stop from stopping the broker.
            env = dict(display.env())
            env.pop("ECCE_NO_REAP", None)
            subprocess.run([os.path.join(apps.INSTALL, "bin", "ecce-gateway-stop")],
                           env=env, timeout=120)
    log = result.log or ""
    # apps.run only sees a crash before the window or while settling; one
    # while the commands run shows in the log or in a signal status.
    died = re.search(r"Segmentation fault|SIGSEGV|SIGABRT|Aborted|"
                     r"terminate called", log)
    check(not result.crashed and not died
          and result.returncode not in (-6, -11),
          "the Organizer did not crash (returncode %s)" % result.returncode,
          log[-2000:])
    for l in log.splitlines():
        if any(k in l for k in ("refreshtimes:", "paintlog:", "ORGANIZER: refresh",
                                "ECCE_TEST_ORGANIZER: tabs")):
            print("  | " + l[:600])
    replies = [l for l in log.splitlines()
               if "ECCE_TEST_ORGANIZER: refreshtimes: " in l]
    check(len(replies) == 3, "three refreshtimes replies (%d)" % len(replies),
          log[-3000:])
    for k, what in ((1, "the Viewer"), (2, "the Editor and the Viewer")):
        if len(replies) > k:
            m = re.search(r"refresh (\S+) total=(\d+) .*formula=\[(.*)\]", replies[k])
            check(bool(m) and m.group(1) == "LiF-1",
                  "after %s closed, the pane refreshed for LiF-1" % what)
            if m:
                check(m.group(3) not in ("", "none"),
                      "LiF-1 formula field filled: %s" % m.group(3))
    tabs = [l.split("ECCE_TEST_ORGANIZER: tabs: ", 1)[1] for l in log.splitlines()
            if "ECCE_TEST_ORGANIZER: tabs: " in l]
    desks = [l.split("ECCE_TEST_ORGANIZER: desk: ", 1)[1] for l in log.splitlines()
             if "ECCE_TEST_ORGANIZER: desk: " in l]
    check(len(tabs) == 3, "three tabs replies (%d)" % len(tabs), log[-3000:])
    check(len(desks) == 7, "seven desk replies (%d)" % len(desks), log[-3000:])
    # Before the first close: Organizer and Viewer; before the second
    # scenario's closes: Organizer, Viewer and Calculation Editor.
    if tabs:
        check(re.search(r"\b1:Viewer\b", tabs[0]) is not None,
              "the Viewer opened as tab 1: " + tabs[0][:200])
    if len(tabs) >= 2:
        check(re.search(r"\b1:", tabs[1]) is None,
              "after tabclose 1 only the Organizer is left: " + tabs[1][:200])
    if len(tabs) == 3:
        # A tool tab is labelled by its tool; the Editor's label names the code.
        check(re.search(r"\b1:Viewer\b", tabs[2]) is not None
              and re.search(r"\b2:(?!Viewer\b)\S", tabs[2]) is not None,
              "Viewer and Calculation Editor opened as tabs 1 and 2: " + tabs[2][:200])
    # Pages in the notebook at each desk reply: tools opened, then closed.
    for i, want in ((0, 2), (1, 1), (2, 1), (3, 3), (4, 2), (5, 1), (6, 1)):
        if len(desks) > i:
            got = re.search(r"pages=(\d+)", desks[i])
            check(got is not None and int(got.group(1)) == want,
                  "desk %d: pages=%d (%s)"
                  % (i, want, got.group(0) if got else "no pages field"))
    for i, d in enumerate(desks):
        print("  | desk %d: %s" % (i, d[:300]))
        m = re.match(r"desk (\d+)x(\d+) shown=(\d) splitter=(\d+)x(\d+) sel=(\S+) pages=(\d+) .*?chain=(.*)", d)
        if not m:
            check(False, "desk reply %d parses: %s" % (i, d[:200]))
            continue
        w, h, shown, sw, sh, sel = (m.group(k) for k in range(1, 7))
        # With a tool tab on top the Organizer's page, and the desk on it,
        # is rightly hidden: desks 0 and 3 (tools just opened) and 4 (the
        # Editor closed, the Viewer selected).
        if i in (0, 3, 4):
            want = "1" if i == 4 else None
            check(sel not in ("0", "none") and (want is None or sel == want),
                  "desk %d: a tool tab is on top (sel=%s)" % (i, sel))
            continue
        check(sel == "0", "desk %d: the Organizer's tab is on top (sel=%s)" % (i, sel))
        check(shown == "1", "desk %d: shown on screen" % i)
        check("(hidden)" not in m.group(8), "desk %d: no hidden window in the chain" % i)
        check(int(w) * 2 >= int(sw) and int(h) * 2 >= int(sh),
              "desk %d: %sx%s at least half of the splitter %sx%s" % (i, w, h, sw, sh))
    # The only harmless desk-panel line is a desk rebuilt on the Organizer's
    # page while a tool tab is on top: not shown, a notebook named, no
    # repair. A shown but undersized desk, or a repair, is the #1237 state.
    bad = [l for l in log.splitlines() if "ORGANIZER: desk panel" in l
           and not (" shown=0 " in l and " book:" in l and "shown again" not in l)]
    check(not bad, "no 'ORGANIZER: desk panel' line other than a desk under "
          "a tool tab", "\n".join(bad)[-3000:])
    paints = [l for l in log.splitlines() if "ECCE_TEST_ORGANIZER: paintlog: " in l]
    check(bool(paints), "paintlog answered", log[-3000:])
    if paints:
        # The paint log names a window by its wx class: the details pane is
        # a wxScrolledWindow beside the project tree.
        check("wxScrolledWindow@" in paints[-1],
              "the details pane was painted after the click: " + paints[-1][-300:])
    shutil.rmtree(work, ignore_errors=True)
    print("FAILED: " + ", ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
