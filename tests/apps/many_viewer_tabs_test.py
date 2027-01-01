#!/usr/bin/env python3
"""One Organizer opens and closes 35 Viewer tabs, then holds five open, without crashing.

Every Viewer canvas has its own GL context and must be its own Coin cache
context.  Under one shared id, Coin kept the first canvas's glGetString()
strings after its tab was closed; on macOS the 30th Viewer opened crashed in
SoGLDisplayList's strcmp on them.  Mesa keeps those strings alive, so on Linux
this guards the open/close cycle and the live contexts rather than the
dangling pointer itself.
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
CYCLES = 35
HELD = 5
failures = []


def check(ok, what, log=""):
    print("  %s %s" % ("ok  " if ok else "FAIL", what), flush=True)
    if not ok:
        failures.append(what)
        print("\n".join("      | " + l[-300:] for l in log.splitlines()[-15:]))


def pages(reply):
    """Tab count from a `tabs` reply: `0:title* 1:title `."""
    head = reply.split("menus=", 1)[0]
    n = 0
    for m in re.finditer(r"(?:^|\s)(\d+):", head):
        if int(m.group(1)) == n:
            n += 1
    return n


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
    work = tempfile.mkdtemp(prefix="manyviewers-",
                            dir=os.environ.get("ECCE_REALUSERHOME"))
    data = os.path.join(work, "data")
    project = os.path.join(data, "users", "local", "p")
    os.makedirs(project)
    shutil.copy(PROJECT_META, os.path.join(project, ".ecce-meta"))
    names = ["LiF-%d" % i for i in range(HELD)]
    for name in names:
        shutil.copytree(LIF, os.path.join(project, name), symlinks=True)
    urls = ["file://" + os.path.join(project, n) for n in names]
    os.environ["ECCE_LOCAL_DATA"] = data
    os.environ["ECCE_ONE_PROCESS"] = "1"
    cmds = os.path.join(work, "many.commands")
    open(cmds, "w").write("")

    def send(line, wait):
        with open(cmds, "a") as f:
            f.write(line + "\n")
        time.sleep(wait)

    def drive(_display):
        time.sleep(15)
        # Open and close: each closed canvas takes its GL context with it.
        for i in range(CYCLES):
            send("start CalculationViewer " + urls[i % HELD], 12)
            send("tabclose 1", 4)
        send("tabs", 2)
        for u in urls:
            send("start CalculationViewer " + u, 12)
        send("tabs", 3)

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
    died = re.search(r"Segmentation fault|SIGSEGV|SIGABRT|Aborted|"
                     r"terminate called", log)
    check(not result.crashed and not died
          and result.returncode not in (-6, -11),
          "the Organizer did not crash (returncode %s)" % result.returncode,
          log[-2000:])
    check("no OpenGL context for this canvas" not in log,
          "every Viewer canvas got a GL context", log[-2000:])
    tabs = [l.split("ECCE_TEST_ORGANIZER: tabs: ", 1)[1]
            for l in log.splitlines() if "ECCE_TEST_ORGANIZER: tabs: " in l]
    for t in tabs:
        print("  | tabs: " + t[:300])
    check(len(tabs) == 2, "tabs answered twice (%d)" % len(tabs), log[-3000:])
    if len(tabs) == 2:
        check(pages(tabs[0]) == 1,
              "after %d opens and closes only the Organizer is left: %s"
              % (CYCLES, tabs[0]))
        check(pages(tabs[1]) == 1 + HELD,
              "%d Viewers held open at the end: %s" % (HELD, tabs[1]))
    shutil.rmtree(work, ignore_errors=True)
    print("FAILED: " + ", ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
