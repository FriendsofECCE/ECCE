#!/usr/bin/env python3
"""A residue label belongs to a residue that is drawn (Andy, 12-27).

    tests/apps/residue_labels_drawn_test.py     own Xvfb, services, local data

Residue labels were drawn for every residue of the structure, whatever was on
screen, because the viewer's residueLabelIndex was left at its default.  In
the pocket view of a docking result that meant the whole receptor's labels
floating around the few residues actually shown, and over the poses inside
the box.

The shipped acetylcholinesterase + huprine example is opened in the Builder:
with the receptor shown the labels cover its residues, and switching to the
pocket view must leave fewer labelled -- the ones still drawn -- not the same
number.

Exit 77 (skip) without an install, Xvfb or the example.
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)

import fixture             # noqa: E402
import run_tests           # noqa: E402
import symmetry_find_test as sym      # noqa: E402
from ecceqm_builder_test import installLocal   # noqa: E402

CALC = os.path.join(REPO, "data", "client", "examples", "docking",
                    "acetylcholinesterase-huprine", "stored", "ache_huprine")
failures = []


def check(ok, what, detail=""):
    print(("ok   " if ok else "FAIL ") + what + ("" if ok else "  " + str(detail)))
    if not ok:
        failures.append(what)
    return ok


def labelled(log):
    """Every 'residuelabels info' answer, in order."""
    out = []
    for n, on in re.findall(r"residuelabels info: labelled=(-?\d+) on=(\d+)", log):
        out.append((int(n), on == "1"))
    return out


def run(display):
    folder = os.path.join(fixture.stateDir(), "residue-labels-localdata")
    urls = installLocal(folder, {"ache_huprine": CALC})
    os.environ["ECCE_LOCAL_DATA"] = folder
    restorePrefs = fixture.settleUpgradeNotices()
    script = ["wait 15000",
              "poses status",
              "residuelabels info",          # off, before anything
              "residuelabels on",
              "wait 1500",
              "residuelabels info",          # the whole receptor
              "poses pocket on",
              "wait 4000",
              "residuelabels info",          # only what the pocket draws
              "poses pocket off",
              "wait 3000",
              "residuelabels info",          # the whole receptor again
              "quit"]
    try:
        #  Without the trailing slash: the panels are registered under the
        #  Builder's own context URL, and a slash it does not carry leaves a
        #  script question looking at no panels at all.
        log = sym.scripted(display, "builder", "ECCE_BUILDER_SCRIPT", script,
                           urls["ache_huprine"].rstrip("/"),
                           {"ECCE_OPEN_PANEL": "Poses", "ECCE_PANEL_MODE": "detail"})
    finally:
        restorePrefs()
        os.environ.pop("ECCE_LOCAL_DATA", None)

    seen = labelled(log)
    if not check(len(seen) >= 4, "the viewer answered for every step",
                 "%s\n%s" % (seen, run_tests._tail(log, 15))):
        return
    before, whole, pocket, again = seen[0][0], seen[1][0], seen[2][0], seen[3][0]
    print("     labelled: off=%d whole=%d pocket=%d back=%d"
          % (before, whole, pocket, again))
    check(whole > 0 and whole != -1,
          "the structure's residues carry labels when they are drawn", whole)
    check(pocket >= 0 and pocket < whole,
          "the pocket view labels fewer residues than the whole receptor",
          (pocket, whole))
    check(pocket > 0, "and still labels the residues it does draw", pocket)
    check(again == whole,
          "leaving the pocket view brings the other labels back", (again, whole))


def main():
    if not os.path.isdir(CALC):
        print("no docked example in %s" % CALC)
        return 77

    def checkApp(display, name, results, verbose=False):
        run(display)
        if failures:
            results.fail("residue-labels", "Residue labels: %s" % "; ".join(failures))
    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "builder"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
