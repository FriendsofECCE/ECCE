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

SOURCE = os.path.join(HERE, "fixtures", "calc-orca-methanol-water-tzvpd")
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
            calc = base.makeCalc(project, "keep", SOURCE)
            # Session 1 stores D3BJ and the grid through the open dialog.
            log = base.runScript(display, calc, [
                "details theory", "ready", "wait 3000",
                "guiw " + T + "SCF.Dispersion D3BJ",
                "guiw " + T + "DFT.Grid DefGrid3",
                "close-details", "runtype GeoVib", "ready",
                "button save", "wait 8000"])
            tail = run_tests._tail(log, 60)
            deck = base.decks(calc)
            sym.check("FAIL" not in log, "session 1: every step worked", tail)
            sym.check(re.search(r"\bD3BJ\b", deck) is not None,
                      "session 1: the deck has D3BJ", deck[:600] + "\n" + tail)
            # The Builder adds fragments (a changed chemical system).
            sym.scripted(display, "builder", "ECCE_BUILDER_SCRIPT",
                         ["wait 4000", "fragments auto", "fragments", "save",
                          "wait 3000", "quit"], "file://" + calc + "/")
            deck = base.decks(calc)
            sym.check(re.search(r"\bD3BJ\b", deck) is not None,
                      "after the Builder save: the deck still has D3BJ", deck[:600])
            # Session 2 opens the stored calculation and never opens Theory Details.
            log = base.runScript(display, calc, [
                "ready", "runtype Energy", "ready",
                "details runtype", "ready", "guiw ES.Runtype.Counterpoise 1",
                "close-details", "button save", "wait 8000"])
            tail = run_tests._tail(log, 60)
            deck = base.decks(calc)
            sym.check("not generated" not in log, "session 2: the save works", tail)
            sym.check(re.search(r"\bD3BJ\b", deck) is not None,
                      "session 2: the deck keeps D3BJ", deck[:600] + "\n" + tail)
            sym.check(re.search(r"DefGrid3", deck, re.I) is not None,
                      "session 2: the deck keeps DefGrid3", deck[:600] + "\n" + tail)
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
