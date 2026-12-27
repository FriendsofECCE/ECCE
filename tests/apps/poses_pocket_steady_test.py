#!/usr/bin/env python3
"""The pocket around the poses does not change from pose to pose (Andy, 12-27).

    tests/apps/poses_pocket_steady_test.py      own Xvfb, services, local data

Pocket view draws the receptor's residues near the ligand as sticks.  Chosen
around the pose on screen, that set changed as the user stepped through the
poses while the box around them stayed put, so there was no steady picture to
compare the poses in.  The residues are now chosen once, around every pose of
the ensemble.

The shipped acetylcholinesterase + huprine example is opened in the Builder
with the Poses panel; the pocket counts are read for each pose in turn and
must be the same number of atoms every time, and more than the ligand alone.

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
POSES = (1, 2, 3)
failures = []


def check(ok, what, detail=""):
    print(("ok   " if ok else "FAIL ") + what + ("" if ok else "  " + str(detail)))
    if not ok:
        failures.append(what)
    return ok


def counts(line):
    """ligand=, pocket= and hidden= of one pocketInfo line."""
    out = {}
    for key in ("ligand", "pocket", "hidden"):
        m = re.search(r"\b%s=(-?\d+)" % key, line)
        if m:
            out[key] = int(m.group(1))
    return out


def run(display):
    folder = os.path.join(fixture.stateDir(), "poses-pocket-localdata")
    urls = installLocal(folder, {"ache_huprine": CALC})
    os.environ["ECCE_LOCAL_DATA"] = folder
    restorePrefs = fixture.settleUpgradeNotices()
    #  The panel is built after the structure and the thumbnails, which on a
    #  slow machine takes a while; ask for its status first so the log says
    #  whether it was there at all when the pocket was asked for.
    script = ["wait 15000", "poses status", "poses pocket on", "wait 4000"]
    for rank in POSES:
        script += ["poses select %d" % rank, "wait 3000", "poses info"]
    script += ["quit"]
    try:
        #  Without the trailing slash: the Builder's own context URL is the
        #  key the panels are registered under, and a slash the context does
        #  not carry leaves the script looking at an empty set of panels.
        log = sym.scripted(display, "builder", "ECCE_BUILDER_SCRIPT", script,
                           urls["ache_huprine"].rstrip("/"),
                           {"ECCE_OPEN_PANEL": "Poses", "ECCE_PANEL_MODE": "detail"})
    finally:
        restorePrefs()
        os.environ.pop("ECCE_LOCAL_DATA", None)

    infos = [counts(line) for line in re.findall(r"poses info: (.*)", log)]
    infos = [c for c in infos if "pocket" in c]
    if not check(len(infos) >= len(POSES),
                 "the panel answered for every pose",
                 "status: %s\n%s" % (re.findall(r"poses status: (.*)", log),
                                     run_tests._tail(log, 15))):
        return
    seen = infos[-len(POSES):]
    print("     " + "  ".join(str(c) for c in seen))
    check(seen[0].get("pocket", 0) > 0 and
          seen[0]["pocket"] > seen[0].get("ligand", 0),
          "the pocket holds more than the ligand", seen[0])
    same = all(c.get("pocket") == seen[0].get("pocket") and
               c.get("hidden") == seen[0].get("hidden") for c in seen)
    check(same, "the same atoms are drawn for every pose",
          [c.get("pocket") for c in seen])
    check(all(c.get("ligand") == seen[0].get("ligand") for c in seen),
          "and the ligand is the same ligand", [c.get("ligand") for c in seen])


def main():
    if not os.path.isdir(CALC):
        print("no docked example in %s" % CALC)
        return 77

    def checkApp(display, name, results, verbose=False):
        run(display)
        if failures:
            results.fail("poses-pocket", "Pocket view: %s" % "; ".join(failures))
    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "builder"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
