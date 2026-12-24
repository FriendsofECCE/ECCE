#!/usr/bin/env python3
"""The Viewer opens for the dynamics task of an MD study, also after a rerun
(#528), headless, in one Organizer.

The task is the imported NaCl-dissolving example (12079 atoms, 101 frames),
in the state of a finished run. Its Viewer is opened as stored, again while it
is open, after a rerun with the Viewer open, and after a rerun with the Viewer
closed. A Viewer opened before the results are stored (an import, a long
trajectory) is empty and must show them when it is asked for again. The rerun is stood in for by what it does to the calculation: Ready
without results, Running, then Complete with the results stored again; no MD
program is needed. A finished task without any structure must open an empty
Viewer whose message log says why. Exit status 77 without Xvfb or GLX.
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
ATOMS = 12079
STUDY = os.path.join("users", "local", "Examples", "General_Chemistry",
                     "Gases,_liquids_and_solids", "nacl-dissolving")
RESULTS = ("Props", "Outputs")
ALL = RESULTS + ("Inputs", "Parameters")
failures = []


def check(ok, what, detail=""):
    print("  %s %s%s" % ("ok  " if ok else "FAIL", what,
                         ": " + detail if detail and not ok else ""), flush=True)
    if not ok:
        failures.append(what)


def empty(calc, folders):
    for d in folders:
        for f in os.listdir(os.path.join(calc, d)):
            if not f.startswith(".ecce"):
                os.unlink(os.path.join(calc, d, f))


def main():
    apps.skipUnlessRunnable()
    if not shutil.which("Xvfb"):
        print("SKIP: no Xvfb")
        return SKIP
    try:
        isolate.apply(apps.INSTALL)
    except isolate.IsolationError as exc:
        print("refusing to run: %s" % exc)
        return 1
    os.environ["ECCE_NO_REAP"] = "1"
    os.environ["ECCE_ONE_PROCESS"] = "1"
    os.environ.pop("DISPLAY", None)
    work = tempfile.mkdtemp(prefix="mdrerun-",
                            dir=os.environ.get("ECCE_REALUSERHOME"))
    data = os.path.join(work, "data")
    os.makedirs(os.path.join(data, "users", "local"))
    os.environ["ECCE_LOCAL_DATA"] = data
    calc = os.path.join(data, STUDY, "dynamics")
    url = "file://" + calc
    cmds = os.path.join(work, "commands")
    open(cmds, "w").close()
    seen = {}

    def answers(verb):
        return [l.split(verb + ": ", 1)[1]
                for l in apps.log_so_far().splitlines()
                if "ECCE_TEST_ORGANIZER: " + verb + ": " in l]

    def send(line, wait=1):
        with open(cmds, "a") as f:
            f.write(line + "\n")
        time.sleep(wait)

    def ask(verb, timeout=60):
        n = len(answers(verb))
        send(verb, 0)
        end = time.time() + timeout
        while time.time() < end and len(answers(verb)) <= n:
            time.sleep(0.2)
        got = answers(verb)
        return got[-1] if len(got) > n else "no answer"

    def state(name):
        send("setstate %s %s" % (url, name), 2)

    def look(what):
        send("start CalculationViewer " + url, 2)
        end = time.time() + 90
        while time.time() < end and "pending=0" not in ask("toolstate"):
            time.sleep(1)
        seen[what] = (ask("tabs"), ask("builderinfo"), ask("toolstate"))

    def closeViewer():
        send("tab 0")
        send("tabclose 1", 4)

    def drive(_display):
        send("examples genchem", 5)
        end = time.time() + 400
        while time.time() < end and not any(
                "ECCE_TEST_ORGANIZER: examples genchem" in l
                for l in apps.log_so_far().splitlines()):
            time.sleep(1)
        if not os.path.isdir(calc):
            return
        kept = os.path.join(work, "kept")

        def restore():
            for d in os.listdir(kept):
                for f in os.listdir(os.path.join(kept, d)):
                    shutil.copy(os.path.join(kept, d, f), os.path.join(calc, d))

        def rerun():
            shutil.rmtree(kept, ignore_errors=True)
            for d in RESULTS:
                shutil.copytree(os.path.join(calc, d), os.path.join(kept, d))
            state("ready")
            empty(calc, RESULTS)
            state("running")
            restore()
            state("completed")

        # The import writes the trajectory in the background.
        trace = os.path.join(calc, "Props", "GEOMTRACE")
        end, size = time.time() + 240, -1
        while time.time() < end:
            now = os.path.getsize(trace) if os.path.exists(trace) else -1
            if now > 0 and now == size:
                break
            size = now
            time.sleep(3)
        # First, while nothing of the task has been read: a task seen once
        # keeps its trajectory in memory.
        for d in ALL:
            shutil.copytree(os.path.join(calc, d), os.path.join(kept, d))
        empty(calc, ALL)
        state("completed")
        look("without a structure")
        restore()
        state("completed")
        look("asked for again once the results are stored")
        closeViewer()
        look("as stored")
        look("again while open")
        rerun()
        look("after a rerun, Viewer open")
        closeViewer()
        rerun()
        look("after a rerun, Viewer closed")

    with xdisplay.Display() as display:
        if display.hasGL() is False:
            print("SKIP: no GLX on the test display, so no Viewer can start")
            return SKIP
        subprocess.run([os.path.join(apps.INSTALL, "bin", "ecce-gateway-start")],
                       env=display.env(), timeout=180)
        try:
            result = apps.run(display, "organizer", windowTimeout=60, settle=5,
                              env={"ECCE_TEST_ORGANIZER": cmds,
                                   "ECCE_NO_EXAMPLE_IMPORT": "1"}, inspect=drive)
        finally:
            env = dict(display.env())
            env.pop("ECCE_NO_REAP", None)
            subprocess.run([os.path.join(apps.INSTALL, "bin", "ecce-gateway-stop")],
                           env=env, timeout=120)
    check(not result.crashed, "the Organizer did not crash",
          (result.log or "")[-1500:])
    check(len(seen) == 6, "all six openings were tried", str(list(seen)))
    for what, (tabs, info, tool) in seen.items():
        check("1:Viewer*" in tabs and "2:" not in tabs,
              what + ": one Viewer tab, in front", tabs[:200])
        check("window=none" in tool and "busy=0" in tool,
              what + ": the start feedback has ended", tool[:200])
        m = re.match(r"atoms=(-?\d+) inscene=1", info)
        if what == "without a structure":
            check(bool(m) and m.group(1) == "0" and
                  "There is no structure to show" in info,
                  what + ": the view is empty and its message says so", info)
            check("emptynotes=1 " in info,
                  what + ": the calculation is read once, not again for its "
                  "own row in the Context list", info)
        else:
            check(bool(m) and int(m.group(1)) == ATOMS and
                  "There is no structure" not in info,
                  what + ": the structure is shown", info)
    shutil.rmtree(work, ignore_errors=True)
    print("FAILED: " + "; ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
