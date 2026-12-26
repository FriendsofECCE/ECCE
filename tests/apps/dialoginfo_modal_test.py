#!/usr/bin/env python3
"""The Organizer hook `dialoginfo` reports an open modal dialog (#1132).

One process: an .xyz file is opened in the Builder, which asks for its units
in the modal "Units Prompt Dialog" before loading. While it is up,
`dialoginfo` must answer `modal title=Units Prompt Dialog buttons=...OK...`;
`answer ok` closes it, after which `dialoginfo` no longer reports a modal.

    tests/apps/dialoginfo_modal_test.py     own Xvfb, services, local data

Same installed tree, isolation and services as run_tests.py (ECCE_TEST_HOME,
ECCE_TEST_WRAPPERS). Exit 77 (skip) without an install or Xvfb.
"""
import os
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
XYZ = os.path.join(HERE, "fixtures", "na-arrangements", "na_4_2.xyz")
failures = []


def check(ok, what, log=""):
    print("  %s %s" % ("ok  " if ok else "FAIL", what), flush=True)
    if not ok:
        failures.append(what)
        print("\n".join("      | " + l[-300:] for l in log.splitlines()[-15:]))


def answers(log, command):
    key = "ECCE_TEST_ORGANIZER: %s: " % command
    return [l.split(key, 1)[1] for l in log.splitlines() if key in l]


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
    os.environ.pop("DISPLAY", None)
    os.environ.pop("ECCE_TEST_XYZ_UNITS", None)   # the prompt must show
    work = tempfile.mkdtemp(prefix="dialoginfo-", dir=os.environ.get("ECCE_REALUSERHOME"))
    data = os.path.join(work, "data")
    project = os.path.join(data, "users", "local", "p")
    os.makedirs(project)
    shutil.copy(PROJECT_META, os.path.join(project, ".ecce-meta"))
    xyz = os.path.join(work, "na.xyz")
    shutil.copy(XYZ, xyz)
    os.environ["ECCE_LOCAL_DATA"] = data
    os.environ["ECCE_ONE_PROCESS"] = "1"
    cmds = os.path.join(work, "dialoginfo.commands")
    open(cmds, "w").close()
    seen = []       # before the prompt, at it, after it

    def drive(_display):
        def tell(line, seconds=60):
            return apps.tell(_display, cmds, line, seconds) or ""

        def until(want, seconds):
            end = time.monotonic() + apps.patience.limit(seconds)
            answer = tell("dialoginfo")
            while want not in answer and time.monotonic() < end:
                time.sleep(0.5)
                answer = tell("dialoginfo")
            return answer
        seen.append(tell("dialoginfo"))
        tell("start Builder file://" + xyz)
        seen.append(until("modal", 60))
        tell("answer ok")
        seen.append(until("none", 20))
        tell("tabs")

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
    info = [a for a in seen if a]
    said = answers(log, "answer ok")
    for line in info + said + answers(log, "tabs"):
        print("  | " + line[:300])
    check(not result.crashed, "the Organizer did not crash", log)
    check(len(info) == 3, "three dialoginfo replies (%d)" % len(info), log)
    if len(info) == 3:
        check(info[0] == "none",
              "no modal dialog before the file is opened: " + info[0])
        check(info[1].startswith("modal title=Units Prompt Dialog ")
              and "OK" in info[1].split("buttons=", 1)[-1].split("|"),
              "the units prompt is reported with its OK button: " + info[1])
        check(info[2] == "none",
              "no modal dialog after `answer ok`: " + info[2])
    check(said == ["answered Units Prompt Dialog"],
          "`answer ok` closed the units prompt: %s" % said, log)
    shutil.rmtree(work, ignore_errors=True)
    print("FAILED: " + ", ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
