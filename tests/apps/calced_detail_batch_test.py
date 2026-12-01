#!/usr/bin/env python3
"""
A scripted `detail` set right after `runtype` must reach the deck (#1366).

The run type dialog sends its widgets' defaults asynchronously and that batch
used to replace a value the script had just set, so the deck carried the
default.  ORCA Geometry Optimization: the dialog's Max Steps default is 20; the
script sets 77 before the batch can have landed and the saved deck must say
MaxIter 77.

Same installed tree, isolation and services as run_tests.py.
"""

import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import calced_details_enabled_test as base  # noqa: E402
import fixture                  # noqa: E402
import run_tests                # noqa: E402
import symmetry_find_test as sym  # noqa: E402

KEY = "ES.Runtype.GeomOpt.MaximumStepsValue"
WANT = "77"


def main():
    def checkApp(display, name, results, verbose=False):
        folder = os.path.join(fixture.stateDir(), "detailbatch-localdata")
        shutil.rmtree(folder, ignore_errors=True)
        project = os.path.join(folder, "users", "local", "p")
        os.makedirs(project)
        shutil.copy(base.PROJECT_META, os.path.join(project, ".ecce-meta"))
        os.environ["ECCE_LOCAL_DATA"] = folder
        restorePrefs = fixture.settleUpgradeNotices()
        try:
            calc = base.makeCalc(project, "orca-geovib",
                                 os.path.join(base.FIX, "calc-orca-water-ccpvdz"),
                                 "GeoVib")
            # ECCE_TEST_CALCED, not ECCE_CALCED_SCRIPT: the two hooks take
            # different vocabularies and only this one has `detail` (#1304).
            # No wait between runtype and detail: that is the race.
            steps = ["runtype GeoVib", "detail %s %s" % (KEY, WANT),
                     "details " + KEY, "save", "quit"]
            log = sym.scripted(display, "calced", "ECCE_TEST_CALCED", steps,
                               "file://" + calc + "/")
            tail = run_tests._tail(log, 40)
            held = re.search(r"ECCE_TEST_CALCED: details %s: (.*)" % KEY, log)
            sym.check(held is not None and "%s=%s" % (KEY, WANT) in held.group(1),
                      "the editor still holds %s=%s after the dialog's batch (%s)"
                      % (KEY, WANT, held.group(1) if held else None), tail)
            dirs = re.findall(r"ECCE_TEST_CALCED: save: kept (\S+)", log)
            sym.check(len(dirs) == 1, "the save kept its files (%s)" % dirs, tail)
            if len(dirs) == 1:
                deck = ""
                for f in os.listdir(dirs[0]):
                    if f.endswith(".orcain"):
                        deck = open(os.path.join(dirs[0], f), errors="replace").read()
                sym.check(re.search(r"^\s*MaxIter\s+%s\b" % WANT, deck, re.M) is not None,
                          "the deck says MaxIter %s, not the dialog's default" % WANT,
                          deck)
            if "is kept" not in log and held and "=%s" % WANT in held.group(1):
                print("note: the dialog's batch never differed from the script")
        finally:
            restorePrefs()
            os.environ.pop("ECCE_LOCAL_DATA", None)
        if sym.failures:
            results.fail("calced-detail-batch", "%d wrong: %s"
                         % (len(sym.failures), "; ".join(sym.failures)))
    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "calced"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
