#!/usr/bin/env python3
"""
Tools > Add Hydrogens finishes a crystal structure (#1443).

A hand round found Add Hydrogens leaving six open bonds (Nub6) on a PDB
downloaded from the RCSB, which the Calculation Editor then refuses to
launch ("the molecule has open bonds") with nothing saying where they are.

The Builder opens the receptor, runs the menu's own Add Hydrogens through
the `addhydrogens` script hook, and reports how many hydrogens it made and
how many open bonds it left, with the residues they are in.

Same installed tree, isolation and services as run_tests.py.  Exit 77 (skip)
without an install, Xvfb or the fixture.
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)

import run_tests          # noqa: E402
import symmetry_find_test as sym  # noqa: E402

PDB = os.path.join(REPO, "tests", "dock", "fixtures", "1iep.pdb")

failures = []


def check(ok, what, detail=""):
    print("%s  %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        failures.append(what)
        if detail:
            print(detail)


def run(display):
    if not os.path.exists(PDB):
        print("SKIP: no 1iep.pdb fixture")
        return
    log = sym.scripted(display, "builder", "ECCE_BUILDER_SCRIPT",
                       ["wait 4000", "addhydrogens", "wait 8000", "quit"],
                       "file://" + PDB)
    m = re.search(r"addhydrogens h=(\d+) added=(\d+) nubs=(\d+) in(.*)", log)
    check(m is not None, "Add Hydrogens ran", run_tests._tail(log, 15))
    if not m:
        return
    h, added, nubs, where = (int(m.group(1)), int(m.group(2)),
                             int(m.group(3)), m.group(4).strip())
    check(added > 3000, "it added the protein's hydrogens (%d of %d)" % (added, h),
          run_tests._tail(log, 15))
    check(nubs == 0,
          "it leaves no open bond behind (%d, in %s)" % (nubs, where),
          run_tests._tail(log, 15))


def main():
    def checkApp(display, name, results, verbose=False):
        run(display)
        if failures:
            results.fail("addh-structure", "Add Hydrogens: %s" % "; ".join(failures))
    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "builder"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
