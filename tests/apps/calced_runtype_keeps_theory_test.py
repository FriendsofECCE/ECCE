#!/usr/bin/env python3
"""Changing the run type keeps the Theory Details values (#1379).

An ORCA calculation with Dispersion D3BJ and a non-default grid lost both
from the generated deck when its run type was switched to Energy and saved.
Checked: the deck still has D3BJ and DefGrid3 after GeoVib -> Energy.
Exit 77 (skip) without an install or Xvfb.
"""

import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)

import fixture    # noqa: E402
import run_tests  # noqa: E402
import symmetry_find_test as sym  # noqa: E402
import calced_script_solvation_test as base  # noqa: E402

SOURCE = os.path.join(HERE, "fixtures", "calc-water-orca-nbo")
T = "ES.Theory."


def main():
    def checkApp(display, name, results, verbose=False):
        folder = os.path.join(fixture.stateDir(), "runtype-keeps-localdata")
        shutil.rmtree(folder, ignore_errors=True)
        project = os.path.join(folder, "users", "local", "p")
        os.makedirs(project)
        shutil.copy(base.PROJECT_META, os.path.join(project, ".ecce-meta"))
        os.environ["ECCE_LOCAL_DATA"] = folder
        restorePrefs = fixture.settleUpgradeNotices()
        try:
            for label, extra in (("plain", []),
                                 ("with runtype details",
                                  ["details runtype", "ready",
                                   "guiw ES.Runtype.ORCA.UseNBO 1"])):
                calc = base.makeCalc(project, "keep-" + label.split()[0], SOURCE)
                log = base.runScript(display, calc, [
                    "runtype GeoVib", "ready",
                    "guiw " + T + "SCF.Dispersion D3BJ",
                    "guiw " + T + "DFT.Grid DefGrid3",
                    "details " + T,
                    "runtype Energy", "ready",
                    "details " + T] + extra + [
                    "close-details", "button save", "wait 8000"])
                tail = run_tests._tail(log, 60)
                deck = base.decks(calc)
                sym.check("not generated" not in log, label + ": the save works", tail)
                sym.check(re.search(r"\bD3BJ\b", deck) is not None,
                          label + ": the deck keeps D3BJ", deck[:600] + "\n" + tail)
                sym.check(re.search(r"DefGrid3", deck, re.I) is not None,
                          label + ": the deck keeps DefGrid3", deck[:600] + "\n" + tail)
        finally:
            restorePrefs()
            os.environ.pop("ECCE_LOCAL_DATA", None)
        if sym.failures:
            results.fail("calced-runtype-keeps-theory", "%d wrong: %s"
                         % (len(sym.failures), "; ".join(sym.failures)))
    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "calced"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
