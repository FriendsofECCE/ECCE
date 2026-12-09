#!/usr/bin/env python3
"""A Builder save keeps the Metadynamics Editor's details values (#1381).

The editor replaced every stored theory/runtype value with an empty set when
the structure was newer than the input, so the next save regenerated the
deck from the dialog defaults.  Checked: a non-default plane-wave cutoff and
CPMD time step survive a Builder save and a second editor save.
Exit 77 (skip) without an install or Xvfb.  Not in ctest: MetaEd aborts on
any calculation while MetaDyn has no resource type (no Metadynamics.edml).
"""

import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import fixture    # noqa: E402
import run_tests  # noqa: E402
import symmetry_find_test as sym  # noqa: E402
import calced_script_solvation_test as base  # noqa: E402

SOURCE = os.path.join(HERE, "fixtures", "calc-orca-methanol-water-tzvpd")
# key -> value stored as the user's choice: sensitive and to be written
CHANGED = {"ES.Theory.NWPW.UseCutoff": "1", "ES.Theory.NWPW.Cutoff": "45",
           "ES.Runtype.CPMD.TimeStep": "7.5"}


def deck(calc):
    found = []
    inputs = os.path.join(calc, "Inputs")
    for n in sorted(os.listdir(inputs)) if os.path.isdir(inputs) else []:
        if n.endswith((".nw", ".in")):
            found.append(open(os.path.join(inputs, n), errors="replace").read())
    return "\n".join(found)


def setStored(calc, changes):
    """Edit SetupParams as a details dialog OK would have stored it."""
    path = os.path.join(calc, "Parameters", "SetupParams")
    lines, seen = [], set()
    for line in open(path, errors="surrogateescape"):
        f = line.rstrip("\n").split("|")
        if f[0] in changes and len(f) >= 6:
            f[1], f[3], f[4] = changes[f[0]], "1", "1"
            seen.add(f[0])
        lines.append("|".join(f) + "\n")
    open(path, "w", errors="surrogateescape").writelines(lines)
    return seen


def runScript(display, calc, steps):
    return sym.scripted(display, "metadyn", "ECCE_METAED_SCRIPT",
                        ["wait 6000"] + steps + ["quit"], "file://" + calc + "/")


def main():
    def checkApp(display, name, results, verbose=False):
        folder = os.path.join(fixture.stateDir(), "metaed-keeps-localdata")
        shutil.rmtree(folder, ignore_errors=True)
        project = os.path.join(folder, "users", "local", "p")
        os.makedirs(project)
        shutil.copy(base.PROJECT_META, os.path.join(project, ".ecce-meta"))
        os.environ["ECCE_LOCAL_DATA"] = folder
        restorePrefs = fixture.settleUpgradeNotices()
        try:
            calc = base.makeCalc(project, "meta", SOURCE)
            for n in os.listdir(os.path.join(calc, "Inputs")):
                os.remove(os.path.join(calc, "Inputs", n))
            # Session 1 fetches the dialog defaults and saves a deck.
            log = runScript(display, calc, ["ready", "wait 2000", "save",
                                            "wait 8000"])
            tail = run_tests._tail(log, 60)
            sym.check("ECCE_METAED_SCRIPT: save: ok" in log,
                      "session 1: the save ran", tail)
            sym.check("car-parrinello" in deck(calc),
                      "session 1: a metadynamics deck is written",
                      deck(calc)[:600] + "\n" + tail)
            seen = setStored(calc, CHANGED) if os.path.exists(
                os.path.join(calc, "Parameters", "SetupParams")) else set()
            sym.check(seen == set(CHANGED),
                      "session 1 stored every changed key (%s)" % sorted(seen),
                      tail)
            # The Builder adds fragments (a changed chemical system).
            sym.scripted(display, "builder", "ECCE_BUILDER_SCRIPT",
                         ["wait 4000", "fragments auto", "fragments", "save",
                          "wait 3000", "quit"], "file://" + calc + "/")
            # Session 2 opens the stored calculation and saves.
            log = runScript(display, calc, ["ready", "wait 2000",
                                             "values ES.", "save", "wait 8000"])
            tail = run_tests._tail(log, 60)
            text = deck(calc)
            sym.check("Chemical system has changed" in log,
                      "session 2: the editor saw the structure change", tail)
            sym.check("ECCE_METAED_SCRIPT: save: ok" in log,
                      "session 2: the save ran", tail)
            sym.check(re.search(r"^\s*cutoff\s+45\b", text, re.M) is not None,
                      "session 2: the deck keeps cutoff 45",
                      text[:900] + "\n" + tail)
            sym.check(re.search(r"^\s*time_step\s+7\.5\b", text, re.M)
                      is not None,
                      "session 2: the deck keeps time_step 7.5",
                      text[:900] + "\n" + tail)
        finally:
            restorePrefs()
            os.environ.pop("ECCE_LOCAL_DATA", None)
        if sym.failures:
            results.fail("metaed-structure-keeps-details", "%d wrong: %s"
                         % (len(sym.failures), "; ".join(sym.failures)))
    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "metadyn"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
