#!/usr/bin/env python3
"""A calculation with no code (docking structure holder, import) must show the
calculation overview, not the raw Namespace/Name/Value property table.

    tests/apps/organizer_codeless_panel_test.py

Same installed tree and isolation as run_tests.py (ECCE_TEST_HOME).
Exit 77 (skip) without an install or Xvfb.
"""
import os
import re
import shutil
import subprocess
import time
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
    project = os.path.join(data, "users", "local", "alpha")
    os.makedirs(project)
    shutil.copy(PROJECT_META, os.path.join(project, ".ecce-meta"))
    coded = os.path.join(project, "coded")
    codeless = os.path.join(project, "codeless")
    shutil.copytree(CALC, coded, symlinks=True)
    shutil.copytree(CALC, codeless, symlinks=True)
    meta = os.path.join(codeless, ".ecce-meta")
    with open(meta) as handle:
        text = handle.read()
    text = re.sub(r"(ecce:application\t\t)\S*", r"\1", text)
    with open(meta, "w") as handle:
        handle.write(text)
    script = os.path.join(work, "commands")
    with open(script, "w") as handle:
        for url in (coded, codeless):
            handle.write("panelkind file://%s\n" % url)
    result = apps.run(display, "organizer", windowTimeout=60, settle=30,
                      env={"ECCE_TEST_ORGANIZER": script,
                           "ECCE_TEST_ORGANIZER_NOLAUNCH": "1",
                           "ECCE_ORGANIZER_OPEN": "file://" + coded})
    log = result.log or ""
    what = "Organizer, calculation without a code"
    if result.crashed:
        return fail(what, "CRASHED (%s)" % result.signalName, log)
    got = re.findall(r"ECCE_TEST_ORGANIZER: panelkind\b.*?: (ok.*)$", log,
                     re.M)
    if len(got) < 2:
        return fail(what, "panelkind not answered", log)
    for label, answer in (("calculation with a code", got[-2]),
                          ("calculation without a code", got[-1])):
        if answer != "ok CalculationContextPanel":
            fail(label, "wrong panel: %s" % answer, log)
        else:
            print("ok    " + label)


def check(display, results, verbose=False):
    """run_tests.py entry."""
    folder = tempfile.mkdtemp(prefix="orgcodeless-",
                              dir=os.environ.get("ECCE_REALUSERHOME"))
    data = os.path.join(folder, "data")
    os.makedirs(os.path.join(data, "users", "local"))
    os.environ["ECCE_LOCAL_DATA"] = data
    del failures[:]
    results.checks += 1
    try:
        run(display, data, folder)
    finally:
        os.environ.pop("ECCE_LOCAL_DATA", None)
        shutil.rmtree(folder, ignore_errors=True)
    for failure in failures:
        results.fail("organizer codeless panel", failure)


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
    work = tempfile.mkdtemp(prefix="orgcodeless-",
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
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
