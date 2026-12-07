#!/usr/bin/env python3
"""Closing a Viewer tab with other tabs open must not paint an empty window (#1349).

Three Viewers open on stored calculations; an inactive tab, the selected tab
and the last tool tab are closed in turn under `paintlog on pixels`.  The log
reports `blank=N` (paints of the main window while the notebook had no shown
page), the paint order (the tab bar must be drawn before the tool's windows
are reparented, `mark:moved`), and what the X server showed at each mark.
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
# A frame is bad when its black share exceeds the larger of the frames
# before and after the close by this much (per mille), or when one colour
# covers this much of the window.
BLACK_MARGIN = 100
FLAT = 990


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
    work = tempfile.mkdtemp(prefix="closeblank-",
                            dir=os.environ.get("ECCE_REALUSERHOME"))
    data = os.path.join(work, "data")
    project = os.path.join(data, "users", "local", "p")
    os.makedirs(project)
    shutil.copy(PROJECT_META, os.path.join(project, ".ecce-meta"))
    names = ("LiF-1", "LiF-1-1", "LiF-1-2")
    for name in names:
        shutil.copytree(LIF, os.path.join(project, name), symlinks=True)
    urls = ["file://" + os.path.join(project, n) for n in names]
    os.environ["ECCE_LOCAL_DATA"] = data
    os.environ["ECCE_TIMING"] = "1"
    os.environ["ECCE_ONE_PROCESS"] = "1"
    cmds = os.path.join(work, "close.commands")
    open(cmds, "w").write("")

    def send(line, wait):
        with open(cmds, "a") as f:
            f.write(line + "\n")
        time.sleep(wait)

    # Organizer + three Viewers, the last one selected.  Closed in turn: an
    # inactive tab, the selected tab, the last tool tab (back to the
    # Organizer).  (tab to close, tabs before, tabs after, selected after)
    steps = (("inactive", 2, 4, 3, 2), ("selected", 2, 3, 2, 1),
             ("last", 1, 2, 1, 0))

    def drive(_display):
        time.sleep(15)
        for u in urls:
            send("start CalculationViewer " + u, 25)
        for _name, n, _before, _after, _sel in steps:
            send("tabs", 2)
            send("paintlog on pixels", 1)
            send("tabclose %d" % n, 6)
            send("paintlog", 2)
        send("tabs", 2)

    with xdisplay.Display() as display:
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
        if any(k in l for k in ("paintlog:",
                                "ECCE_TEST_ORGANIZER: tabs")):
            print("  | " + l)
    tabs = [l.split("ECCE_TEST_ORGANIZER: tabs: ", 1)[1]
            for l in log.splitlines() if "ECCE_TEST_ORGANIZER: tabs: " in l]
    paints = [l.split("paintlog: ", 1)[1] for l in log.splitlines()
              if "ECCE_TEST_ORGANIZER: paintlog: paints=" in l]
    check(len(tabs) == len(steps) + 1 and len(paints) == len(steps),
          "tabs and paintlog answered for every close (%d, %d)"
          % (len(tabs), len(paints)), log[-3000:])
    for i, (name, _n, before, after, sel) in enumerate(steps):
        if i + 1 < len(tabs):
            check(pages(tabs[i])[0] == before,
                  "%s: %d tabs before the close: %s" % (name, before, tabs[i]))
            check(pages(tabs[i + 1]) == (after, sel),
                  "%s: %d tabs after, tab %d selected: %s"
                  % (name, after, sel, tabs[i + 1]))
        if i < len(paints):
            checkClose(name, paints[i])
    shutil.rmtree(work, ignore_errors=True)
    print("FAILED: " + ", ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


def pages(reply):
    """(tab count, selected index) from a `tabs` reply: `0:title* 1:title `."""
    head = reply.split("menus=", 1)[0]
    starts = []
    for m in re.finditer(r"(?:^|\s)(\d+):", head):
        if int(m.group(1)) == len(starts):
            starts.append(m.start(1))
    starts.append(len(head))
    sel = [i for i in range(len(starts) - 1)
           if head[starts[i]:starts[i + 1]].rstrip().endswith("*")]
    return len(starts) - 1, sel[0] if len(sel) == 1 else None


def checkClose(name, report):
    m = re.search(r"paints=(\d+) blank=(\d+)", report)
    check(bool(m) and int(m.group(1)) > 0, "%s: the close painted the window" % name)
    # No paint may find the notebook without a shown page.
    check(m is not None and int(m.group(2)) == 0,
          "%s: no paint of the host without a shown page (blank=%s)"
          % (name, m.group(2) if m else "?"))
    seq = report.split("seq=", 1)[-1].split(" px=", 1)[0]
    names = [e.split("+")[0] for e in seq.split(",") if e]
    begin = names.index("mark:release-begin") if "mark:release-begin" in names else -1
    moved = names.index("mark:moved") if "mark:moved" in names else -1
    bar = [i for i, n in enumerate(names)
           if n.startswith("wxAuiTabCtrl@") and i > begin]
    check(begin >= 0 and moved > begin and bool(bar) and bar[0] < moved,
          "%s: tab bar painted before the reparent (begin=%d bar=%s moved=%d)"
          % (name, begin, bar[:1], moved))
    # What the X server shows at each step of the close: b = black, d = the
    # most common colour, per mille of the main window's client area.  A
    # frame drawn while frozen comes out black; a blank one is one colour.
    px = {k: (int(b), int(d)) for k, b, d in
          re.findall(r"([\w-]+):b(\d+)/d(\d+)", report.split(" px=", 1)[-1])}
    check(all(k in px for k in ("release-begin", "removed", "painted",
                                "moved", "end")),
          "%s: pixels captured at every mark (%s)" % (name, px))
    if "release-begin" in px and "end" in px:
        ref = max(px["release-begin"][0], px["end"][0])
        flat = max(px["release-begin"][1], px["end"][1])
        # An undrawn page leaves its area in one colour; the tab bar alone
        # keeps the window short of FLAT, so also compare with the frames
        # before and after.
        bad = {k: v for k, v in px.items()
               if v[0] > ref + BLACK_MARGIN or v[1] >= FLAT
               or v[1] > flat + BLACK_MARGIN}
        check(not bad, "%s: no black or blank frame reaches the screen: %s"
              % (name, px))


if __name__ == "__main__":
    sys.exit(main())
