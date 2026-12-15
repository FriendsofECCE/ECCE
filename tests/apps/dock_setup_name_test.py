#!/usr/bin/env python3
"""Docking set-up: a second docking in the same project (#1450).

The Name box offered "docking" whatever the project held, and
DockSetupCalc::create refuses a name that is already there, so the second
docking stored its structures and created nothing.  Here: make one docking,
then open the dialog again -- the name offered must be free and Create must be
enabled, and typing the used name must disable Create instead of failing after
the dialog has closed.

    tests/apps/dock_setup_name_test.py     own Xvfb, services, local data

Same installed tree, isolation and services as run_tests.py (ECCE_TEST_HOME,
ECCE_TEST_WRAPPERS). Exit 77 (skip) without an install or Xvfb.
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
FIXT = os.path.join(HERE, "..", "dock", "fixtures")
failures = []


def check(ok, what, log=""):
    print("  %s %s" % ("ok  " if ok else "FAIL", what))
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
    work = tempfile.mkdtemp(prefix="docksetupname-", dir=os.environ.get("ECCE_REALUSERHOME"))
    data = os.path.join(work, "data")
    project = os.path.join(data, "users", "local", "p")
    os.makedirs(project)
    shutil.copy(PROJECT_META, os.path.join(project, ".ecce-meta"))
    os.environ["ECCE_LOCAL_DATA"] = data
    os.environ["ECCE_TEST_ORGANIZER_NOLAUNCH"] = "1"
    cmds = os.path.join(work, "dock.commands")
    pdb = os.path.abspath(os.path.join(FIXT, "1iep.pdb"))
    open(cmds, "w").write("docksetup show file://%s\n" % project)

    def bytesUnder(path):
        total = 0
        for dirpath, _dirs, names in os.walk(path):
            for name in names:
                try:
                    total += os.path.getsize(os.path.join(dirpath, name))
                except OSError:
                    pass
        return total

    def drive(_display):
        time.sleep(15)

        #  Splitting and storing 1IEP (4,710 atoms) takes as long as the host
        #  takes, and Create answers before the structure is written.  Each
        #  step waits for what it produces in the project instead of for a
        #  guessed number of seconds: with fixed delays this test fails as
        #  though the names were wrong whenever the machine is busy (the same
        #  trap as dock_setup_bonds_test).
        def step(text, done=None, timeout=300):
            open(cmds, "a").write(text + "\n")
            if done is None:
                time.sleep(3)
                return True
            for _ in range(timeout):
                time.sleep(1)
                if done():
                    return True
            print("    step timed out: " + text[:120])
            return False

        def stored(name, least):
            path = os.path.join(project, name)
            return os.path.isdir(path) and bytesUnder(path) > least

        def split(suffix=""):
            return (stored("1iep-receptor" + suffix, 200000) and
                    stored("1iep-ligand" + suffix, 1000))

        # First docking: the complex split into receptor and ligand, created
        # under the name the dialog offers in an empty project.
        step("docksetup split yes")
        step("docksetup copies no")
        step("docksetup file " + pdb)
        step("docksetup open receptor", split)
        step("docksetup info")
        step("answer ok", lambda: stored("docking", 500000))
        # Second docking in the same project.
        step("docksetup show file://%s" % project)
        time.sleep(5)   # the dialog lists the project first
        #  A new dialog object holds no answers: without these the Open
        #  File... handler puts up the protein-and-ligand question and waits
        #  there for an answer no one sends.
        step("docksetup split yes")
        step("docksetup copies no")
        step("docksetup file " + pdb)
        step("docksetup open receptor", lambda: split("-2"))
        step("docksetup info")
        # The first one's name must be refused in the dialog, not after it
        # has closed.
        step("docksetup name docking")
        step("docksetup name docking-2")
        step("answer cancel", lambda: not os.path.isdir(
            os.path.join(project, "1iep-receptor-2")))
        time.sleep(5)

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
    infos = re.findall(r"docksetup info: (.*)", log)
    first = infos[0] if infos else ""
    second = infos[1] if len(infos) > 1 else ""
    check("name=docking" in first and "ok=1" in first,
          "the first docking in an empty project is offered the name docking", first or log)
    # The calculation itself, not just the message: the first "answer ok" must
    # have made it, or the second part would test nothing.
    made = sorted(e for e in os.listdir(project) if not e.startswith("."))
    check("docking" in made, "the first Create made a calculation named docking",
          "project holds: " + ", ".join(made))
    check("name=docking-2" in second and "ok=1" in second,
          "the second docking is offered a free name, with Create enabled (#1450)",
          second or log)
    # Typing the used name must disable Create; a free one re-enables it.
    #  The hook echoes the argument too: "docksetup name docking: ...".
    taken = re.findall(r"docksetup name \S+: (.*)", log)
    check(len(taken) > 1 and "name=docking " in taken[0] + " " and "ok=0" in taken[0],
          "typing the name of an existing calculation disables Create (#1450)",
          "\n".join(taken) or log)
    check(len(taken) > 1 and "name=docking-2" in taken[1] and "ok=1" in taken[1],
          "a free name enables Create again (#1450)", "\n".join(taken) or log)
    # Cancel takes back what the second dialog stored: docking plus the first
    # pair of structures is all the project may hold.
    left = sorted(e for e in os.listdir(project) if not e.startswith("."))
    check(len(left) == 3, "Cancel leaves only the first docking and its structures",
          "left: " + ", ".join(left))
    shutil.rmtree(work, ignore_errors=True)
    print("FAILED: " + ", ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
