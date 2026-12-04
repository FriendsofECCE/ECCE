#!/usr/bin/env python3
"""Closing a Viewer tab with other tabs open must not paint an empty window (#1349).

Three Viewers open on stored calculations, `paintlog on`, one tab is closed.
The log reports `blank=N`: paints of the main window while the notebook had
no shown page.  Marks (`mark:*`) and `+<ms>` stamps show where the time goes.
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

    def drive(_display):
        time.sleep(15)
        for u in urls:
            send("start CalculationViewer " + u, 25)
        send("tabs", 2)
        send("paintlog on", 1)
        send("tabclose 2", 6)
        send("paintlog", 2)
        send("tabs", 2)

    with xdisplay.Display() as display:
        subprocess.run([os.path.join(apps.INSTALL, "bin", "ecce-gateway-start")],
                       env=display.env(), timeout=180)
        try:
            result = apps.run(display, "organizer", windowTimeout=60, settle=10,
                              env={"ECCE_TEST_ORGANIZER": cmds}, inspect=drive)
        finally:
            subprocess.run([os.path.join(apps.INSTALL, "bin", "ecce-gateway-stop")],
                           env=display.env(), timeout=120)
    log = result.log or ""
    check(not result.crashed, "the Organizer did not crash", log)
    for l in log.splitlines():
        if any(k in l for k in ("paintlog:", "ECCE_TIMING release",
                                "ECCE_TEST_ORGANIZER: tabs")):
            print("  | " + l[:1500])
    tabs = [l for l in log.splitlines() if "ECCE_TEST_ORGANIZER: tabs" in l]
    check(len(tabs) == 2 and tabs[0].count(":") >= 4,
          "four tabs before the close, fewer after: %s" % tabs, log[-3000:])
    paints = [l for l in log.splitlines() if "ECCE_TEST_ORGANIZER: paintlog: " in l]
    check(bool(paints), "paintlog answered", log[-3000:])
    if paints:
        m = re.search(r"paints=(\d+) blank=(\d+)", paints[-1])
        check(bool(m) and int(m.group(1)) > 0, "the close painted the window")
        print("  | blank=%s" % (m.group(2) if m else "?"))
        # The tab bar must be drawn again within 150 ms of the release
        # starting; before the fix the window stayed blank for ~400 ms.
        stamps = re.findall(r"(?:^|,)([^,*]+?)\+(\d+)ms", paints[-1].split("seq=", 1)[-1])
        begin = [int(t) for n, t in stamps if n == "mark:release-begin"]
        tabbar = [int(t) for n, t in stamps if n.startswith("wxAuiTabCtrl@")
                  and begin and int(t) >= begin[0]]
        check(bool(begin) and bool(tabbar) and tabbar[0] - begin[0] <= 150,
              "tab bar painted %s ms after the close began (limit 150)"
              % (tabbar[0] - begin[0] if begin and tabbar else "never"))
    shutil.rmtree(work, ignore_errors=True)
    print("FAILED: " + ", ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
