#!/usr/bin/env python3
"""Builder: Ctrl+S on an edited structure puts no window on screen while the
save runs (#1576).

    tests/apps/builder_save_flash_test.py         own Xvfb and services

On GNOME a grey box over the 3-D view and a box with the last log line at
the window's top left showed for the length of the save and went when it
ended. The scene command "savewatch" sends Ctrl+S as the accelerator does
and, at each stage of the save, lists every window on screen that was not
before it: mapped GTK top-level windows (popups, tooltips), native child
windows of the Builder and its shown wx windows.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps                 # noqa: E402
import fixture              # noqa: E402
import pbc_ux_test          # noqa: E402
from builder_panes_test import run, lines, _Results   # noqa: E402

STAGES = ("start", "busy", "stored", "thumb")


def check(display, results):
    url, error = pbc_ux_test.install("saveflash-unrun", pbc_ux_test.notRun)
    if error:
        results.fail("builder save flash", "cannot install fixture: %s" % error)
        return
    for mode in ("classic", "detail"):
        results.checks += 1
        tag = "builder save flash (%s)" % mode
        work = run(display, results, "saveflash-" + mode, url,
                   ["savewatch s"], mode)
        got = lines(work, "s")
        if not got:
            results.fail(tag, "no savewatch output")
            continue
        for line in got:
            print("  %s: %s" % (mode, line))
        reached = [l.split()[0] for l in got if l.split()[1:2] == ["checked"]]
        if list(reached) != list(STAGES):
            results.fail(tag, "save stages reached %s, expected %s"
                         % (reached, list(STAGES)))
        if "dirty 0" not in got:
            results.fail(tag, "the structure is still unsaved after Ctrl+S")
        for line in got:
            if " new " in line:
                results.fail(tag, "shown during the save: " + line)


def main():
    import isolate
    import xdisplay

    for var in ("ECCE_DATASERVER_PORT", "ECCE_BROKER_PORT"):
        os.environ.pop(var, None)
    os.environ["ECCE_REALUSER"] = fixture.USER
    if not apps.installed("builder"):
        print("SKIP  no installed builder")
        return 77
    settings = isolate.apply(apps.INSTALL)
    isolate.killLeftovers(settings["ECCE_REALUSERHOME"])
    os.environ["ECCE_NO_REAP"] = "1"

    results = _Results()
    xdisplay.SCREEN = "1920x1200x24"
    with xdisplay.Display() as display:
        log = []
        apps.startServices(display, log)
        try:
            if not all(apps.serviceState(display).values()):
                print("FAIL  services did not come up: %s" % log)
                return 1
            fixture.ensureRealUserAccount()
            restore = fixture.settleUpgradeNotices()
            try:
                check(display, results)
            finally:
                restore()
        finally:
            apps.stopServices(display)
    for failure in results.failures:
        print("FAIL  " + failure)
    if not results.failures:
        print("PASS  builder save flash")
    return 1 if results.failures else 0


if __name__ == "__main__":
    sys.exit(main())
