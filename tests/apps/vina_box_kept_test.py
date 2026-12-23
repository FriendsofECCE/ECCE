#!/usr/bin/env python3
"""
A search box placed in the Builder survives into the Calculation Editor (#1410).

Docking Box Around Selection stores the box with the calculation and puts the
job back to Created, which is exactly the state in which the editor used to
start from empty values: the box the user had just placed was back at its
defaults before it could be saved, and the editor still showed "the search
box has not been placed".

A copy of a shipped docking example is opened in the Builder, the ligand is
selected and a box placed round it; the editor is then opened on the same
calculation and asked for the stored values.  The copy is put back to Created
first, as Duplicate would: the Builder edits nothing that has been submitted
(PropertyTask::isReadOnly), so on the example as shipped the box is refused
and what the Builder draws is the automatic one.

Same installed tree, isolation and services as run_tests.py (ECCE_TEST_HOME,
ECCE_TEST_WRAPPERS).  Exit 77 (skip) without an install, Xvfb or the example.
"""
import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)

import fixture            # noqa: E402
import run_tests          # noqa: E402
import symmetry_find_test as sym  # noqa: E402
from ecceqm_builder_test import installLocal   # noqa: E402

EXAMPLE = os.path.join(REPO, "data", "client", "examples", "docking",
                       "acetylcholinesterase-huprine", "stored", "ache_huprine")
DECK = os.path.join(EXAMPLE, "Inputs", "vina.vinain")
AXES = ("X", "Y", "Z")

failures = []


def check(ok, what, detail=""):
    print("%s  %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        failures.append(what)
        if detail:
            print(detail)
    return ok


def makeEditable(calc):
    """The copy back to Created, as the Organizer's Duplicate leaves it.

    A box may be placed in a calculation that has not been submitted; the
    shipped example is Complete, so without this the Builder refuses the
    placement and the test measures the automatic box instead.
    """
    meta = os.path.join(calc, ".ecce-meta")
    text = open(meta).read()
    text = re.sub(r"(:state\t+)\S+", r"\1Created", text)
    open(meta, "w").write(text)


def run(display):
    if not os.path.exists(DECK):
        print("SKIP: %s is missing" % DECK)
        return
    ligand = re.search(r"^#\| LIGAND_ATOMS=(\S+)", open(DECK).read(), re.M)
    if not ligand:
        print("SKIP: the example's deck names no ligand atoms")
        return
    folder = os.path.join(fixture.stateDir(), "vina-box-kept-localdata")
    urls = installLocal(folder, {"ache_huprine": EXAMPLE})
    url = urls["ache_huprine"]
    makeEditable(os.path.join(folder, "users", "local", "qm", "ache_huprine"))
    os.environ["ECCE_LOCAL_DATA"] = folder
    restorePrefs = fixture.settleUpgradeNotices()
    try:
        log = sym.scripted(display, "builder", "ECCE_BUILDER_SCRIPT",
                           ["wait 6000", "selectatoms " + ligand.group(1),
                            "vinabox 5", "wait 2000", "vinaboxinfo", "quit"],
                           url)
        m = re.search(r"vinaboxinfo: drawn=1 auto=(\d) centre ([\d.-]+) ([\d.-]+) "
                      r"([\d.-]+) size ([\d.-]+) ([\d.-]+) ([\d.-]+)", log)
        if not check(m is not None, "the Builder placed a box round the ligand",
                     run_tests._tail(log, 15)):
            return
        placed = dict(zip(["BoxCenter" + a for a in AXES] +
                          ["BoxSize" + a for a in AXES], m.group(2, 3, 4, 5, 6, 7)))
        check(m.group(1) == "0", "and it is the manual box, not the automatic one")

        want = ["ready"] + ["guivalue ES.Runtype.Vina." + k for k in placed] + \
               ["guivalue ES.Runtype.Vina.BoxAuto",
                "guivalue ES.Runtype.Vina.BoxUnplaced", "info", "quit"]
        log = sym.scripted(display, "calced", "ECCE_CALCED_SCRIPT", want, url)
        got = dict(re.findall(r"CALCED: guivalue (\S+)=(\S*)", log))
        for key, value in placed.items():
            full = "ES.Runtype.Vina." + key
            check(got.get(full) == value,
                  "the editor opens on the placed %s (%s, not %s)"
                  % (key, value, got.get(full, "<none>")),
                  run_tests._tail(log, 20))
        check(got.get("ES.Runtype.Vina.BoxAuto") == "0",
              "the automatic box is off, as the Builder set it (got %s)"
              % got.get("ES.Runtype.Vina.BoxAuto", "<none>"))
        check(got.get("ES.Runtype.Vina.BoxUnplaced") == "0",
              "and the box no longer counts as unplaced (got %s)"
              % got.get("ES.Runtype.Vina.BoxUnplaced", "<none>"))
    finally:
        restorePrefs()
        os.environ.pop("ECCE_LOCAL_DATA", None)
        shutil.rmtree(folder, ignore_errors=True)


def main():
    def checkApp(display, name, results, verbose=False):
        run(display)
        if failures:
            results.fail("vina-box-kept", "Vina box: %s" % "; ".join(failures))
    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "builder"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
