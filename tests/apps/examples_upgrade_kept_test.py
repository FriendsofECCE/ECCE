#!/usr/bin/env python3
"""An old flat example project that the upgrade kept for the user's own
calculations is the user's from then on (headless).

    tests/apps/examples_upgrade_kept_test.py   own Xvfb, services, local data

Examples_Organic is as the layout change (example set 9) leaves it when the
user had calculations of their own in it: marked with the example set
version of that start.  At a later upgrade it must not be swept again: the
user's calculation named like a shipped example (benzene) stays, and the
Organic Chemistry set, which the user does not have, is not brought back.

Same installed tree and isolation as run_tests.py.  Exit 77 (skip) without
an install or Xvfb.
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
import examples_upgrade_test as up   # noqa: E402

SKIP = 77


def run(display, data, problems):
    root = os.path.join(data, "users", "local")
    version = up.exampleSetVersion()
    earlier = str(int(version) - 1)
    mine = os.path.join(HERE, "fixtures", "calc-water-opt")
    up.oldProject(root, "Examples_Organic", {"benzene": mine, "myown": mine})
    meta = os.path.join(root, "Examples_Organic", ".ecce-meta")
    text = open(meta).read().replace("exampleSet\t\t8", "exampleSet\t\t" + earlier)
    with open(meta, "w") as f:
        f.write(text)
    prefs = os.path.join(os.environ["ECCE_REALUSERHOME"], ".ECCE")
    os.makedirs(prefs, exist_ok=True)
    prefFile = os.path.join(prefs, "Organizer")
    with open(prefFile, "w") as f:
        f.write("Organizer.ExampleSet:\t%s\n" % earlier)

    def done():
        try:
            return re.search(r"EXAMPLESET:\s*%s\b" % version,
                             open(prefFile).read(), re.I) is not None
        except OSError:
            return False

    def wait(_display):
        end = time.time() + 600
        while time.time() < end and not done():
            time.sleep(2)

    result = apps.run(display, "organizer", windowTimeout=60, settle=20,
                      env={"ECCE_NO_EXAMPLE_IMPORT": ""}, inspect=wait)
    if result.crashed:
        problems.append("the Organizer crashed (%s)" % result.signalName)
    if not done():
        problems.append("the upgrade did not finish (preference %r)"
                        % open(prefFile).read().strip())
    organic = os.path.join(root, "Examples_Organic")
    left = sorted(d for d in os.listdir(organic) if not d.startswith(".")) \
        if os.path.isdir(organic) else []
    if left != ["benzene", "myown"]:
        problems.append("the user's Examples_Organic holds %s, not benzene "
                        "and myown" % left)
    if os.path.exists(os.path.join(root, "Examples", "Organic_Chemistry")):
        problems.append("the Organic Chemistry set the user did not have "
                        "was imported")
    return result


def main():
    msg = apps.versionMismatch()
    if msg:
        print(msg)
        return SKIP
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
    work = tempfile.mkdtemp(prefix="examples-upgrade-kept-",
                            dir=os.environ.get("ECCE_REALUSERHOME"))
    data = os.path.join(work, "data")
    os.makedirs(os.path.join(data, "users", "local"))
    os.environ["ECCE_LOCAL_DATA"] = data
    problems = []
    result = None
    with xdisplay.Display() as display:
        subprocess.run([os.path.join(apps.INSTALL, "bin", "ecce-gateway-start")],
                       env=display.env(), timeout=180)
        try:
            result = run(display, data, problems)
        finally:
            subprocess.run([os.path.join(apps.INSTALL, "bin",
                                         "ecce-gateway-stop")],
                           env=display.env(), timeout=120)
    if problems:
        print("FAIL  kept project: " + "; ".join(problems))
        print(((result and result.log) or "")[-1500:])
    else:
        print("ok    kept project: the user's calculations stay, no set added")
    if os.environ.get("ECCE_TEST_KEEP"):
        print("kept " + work)
    else:
        shutil.rmtree(work, ignore_errors=True)
    print("FAILED" if problems else "PASSED")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
