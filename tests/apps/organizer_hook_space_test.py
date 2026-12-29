#!/usr/bin/env python3
"""Organizer script hooks take a file URL whose path has a space as %20 (#1596).

    tests/apps/organizer_hook_space_test.py

The hooks (ECCE_TEST_ORGANIZER) split their arguments on white space, and
EcceURL leaves %20 in a file URL alone, so a calculation in a folder such as
"host sites" (what site screening makes) was "no such calculation".  The same
calculation in a folder without a space is the control.

Same installed tree and isolation as run_tests.py.  Exit 77 (skip) without
an install or Xvfb.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)

import apps       # noqa: E402
import isolate    # noqa: E402
import xdisplay   # noqa: E402

SKIP = 77
PROJECT_META = os.path.join(ROOT, "tools", "screenshots", "data",
                            "project.ecce-meta")
CALC = os.path.join(HERE, "fixtures", "calc-water-opt")

failures = []


def fail(what, why, log=""):
    tail = "\n".join("      | " + l for l in (log or "").splitlines()[-15:])
    failures.append(what)
    print("FAIL  %s: %s\n%s" % (what, why, tail))


def run(display, data, work):
    root = os.path.join(data, "users", "local")
    for name in ("plain", "host sites"):
        project = os.path.join(root, name)
        os.makedirs(project)
        shutil.copy(PROJECT_META, os.path.join(project, ".ecce-meta"))
        shutil.copytree(CALC, os.path.join(project, "water"), symlinks=True)
    url = "file://" + root
    commands = ["state %s/plain/water" % url,
                "state %s/host%%20sites/water" % url,
                "select %s/host%%20sites/water" % url,
                "anothercode orca_es _orca - %s/host%%20sites/water" % url]
    script = os.path.join(work, "commands")
    with open(script, "w") as handle:
        handle.write("\n".join(commands) + "\n")
    result = apps.run(display, "organizer", windowTimeout=60, settle=40,
                      env={"ECCE_TEST_ORGANIZER": script,
                           "ECCE_TEST_ORGANIZER_NOLAUNCH": "1",
                           "ECCE_ORGANIZER_OPEN": "%s/plain/water" % url})
    log = result.log or ""
    if result.crashed:
        return fail("Organizer hooks", "CRASHED (%s)" % result.signalName, log)
    got = dict(re.findall(r"ECCE_TEST_ORGANIZER: (\w+ \S+/water): (.*)$",
                          log, re.M))
    control = got.get("state %s/plain/water" % url)
    if not control or "no such" in control:
        return fail("control", "state of the plain calculation: %r" % control,
                    log)
    spaced = got.get("state %s/host%%20sites/water" % url)
    if spaced != control:
        fail("state with %20", "got %r, want %r" % (spaced, control), log)
    else:
        print("ok    state with %%20: %s" % spaced)
    chosen = got.get("select %s/host%%20sites/water" % url)
    if chosen != "ok":
        fail("select with %20", "got %r, want 'ok'" % chosen, log)
    else:
        print("ok    select with %20")
    # A SOURCE list is words too: its %20 must be decoded as well.
    another = re.search(r"ECCE_TEST_ORGANIZER: anothercode [^\n]*?: (.*)$",
                        log, re.M)
    if not another or ": made" not in another.group(1):
        fail("anothercode with %20", "got %r, want 'made'" %
             (another.group(1) if another else None), log)
    else:
        print("ok    anothercode with %20")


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
    print(isolate.describe(settings))
    os.environ["ECCE_NO_REAP"] = "1"
    os.environ["GTK_THEME"] = "Adwaita"
    work = tempfile.mkdtemp(prefix="orghook-",
                            dir=os.environ.get("ECCE_REALUSERHOME"))
    data = os.path.join(work, "data")
    os.makedirs(os.path.join(data, "users", "local"))
    os.environ["ECCE_LOCAL_DATA"] = data
    with xdisplay.Display() as display:
        gateway = os.path.join(apps.INSTALL, "bin", "ecce-gateway-start")
        subprocess.run([gateway], env=display.env(), timeout=180)
        try:
            run(display, data, work)
        finally:
            stop = os.path.join(apps.INSTALL, "bin", "ecce-gateway-stop")
            subprocess.run([stop], env=display.env(), timeout=120)
    shutil.rmtree(work, ignore_errors=True)
    print("FAILED: " + ", ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
