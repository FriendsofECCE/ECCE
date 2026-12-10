#!/usr/bin/env python3
"""No spin control is allocated 1 px wide or high while the Builder opens
and the periodic builder is used (#995), headless.

    tests/apps/spin_width_test.py [--only REGEX]

GTK prints "for_size smaller than min-size ... owner GtkSpinButton" when a
spin control is size-allocated at a size below its theme minimum (three
lines per control: the entry and both buttons).  In each panel layout the
Builder opens the Periodic Builder and the Layer Builder, creates a
lattice, replicates, restores, makes a superlattice, folds, closes and
reopens the pane, and saves (an edited calculation would prompt on
close); the test fails if any such line is in its output.

Same installed tree and isolation as run_tests.py (ECCE_TEST_HOME,
ECCE_TEST_WRAPPERS); exit 77 (skip) without an install or Xvfb.
"""
import argparse
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps          # noqa: E402
import fixture       # noqa: E402
import pbc_ux_test   # noqa: E402

WARNING = "for_size smaller than min-size"
MODES = ("classic", "stacked", "accordion", "detail")
PBC = "Periodic_Builder"
SCRIPT = ["toolmenu %s on" % PBC, "pbcpress create",
          "pbcpress replicate 2", "pbcpress restore",
          "pbcpress super", "pbcpress fold",
          "paneclose " + PBC, "toolmenu %s on" % PBC,
          "toolmenu Layer_Builder on", "paneclose Layer_Builder",
          "toolmenu Layer_Builder on", "pbcpress save"]


def check(display, results, modes):
    state = fixture.stateHome()
    calc, error = pbc_ux_test.install("spin-width", pbc_ux_test.notRun)
    if error:
        results.fail("spin width", "cannot install fixture: " + error)
        return
    args = ("-pipe", fixture.authFile(
        os.path.join(state, ".ECCE", "auth.pipe"), user=fixture.USER),
        "-context", calc)
    for mode in modes:
        results.checks += 1
        work, problems, log = pbc_ux_test.runScene(
            display, "spin-" + mode, ["panelmode " + mode] + SCRIPT, calc,
            args)
        lines = [l for l in log.splitlines() if WARNING in l]
        if lines:
            problems.append("%d spin-control size warnings, first: %s"
                            % (len(lines), lines[0].strip()))
        for p in problems:
            results.fail("spin width %s layout" % mode, p)
        if problems:
            results.notes.append("\n".join(log.splitlines()[-15:]))
    fixture.remove("spin-width")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--only")
    args = parser.parse_args()
    modes = [m for m in MODES if not args.only or re.search(args.only, m)]
    if not modes:
        print("FAIL  --only %r matches no layout (%s)"
              % (args.only, ", ".join(MODES)))
        return 1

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
    xdisplay.SCREEN = pbc_ux_test.SCREEN

    results = pbc_ux_test._Results()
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
                check(display, results, modes)
            finally:
                restore()
        finally:
            apps.stopServices(display)
    for note in results.notes:
        print("  " + note)
    for failure in results.failures:
        print("FAIL  " + failure)
    if not results.failures and not results.checks:
        results.failures.append("no layout was checked")
        print("FAIL  no layout was checked")
    if not results.failures:
        print("PASS  spin width (%d checks)" % results.checks)
    return 1 if results.failures else 0


if __name__ == "__main__":
    sys.exit(main())
