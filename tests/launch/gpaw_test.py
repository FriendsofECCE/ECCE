#!/usr/bin/env python3
"""GPAW through the real Launch (#1545): an LCAO optimisation of water in a box
and a plane-wave energy of bulk silicon (a periodic cell).

Local data, no data server.  Each input is written by the pack's ai.gpaw (as
the Calculation Editor does), stored with a new calculation and run on
`localhost` through Launch, gensub (gpaw_job.py), eccejobmaster, eccejobstore
and eccejobmonitor.  Each must reach "completed":

  * water: TE equal to the last TEVEC frame, GEOMTRACE and TEVEC with one
    frame per optimiser step (at least two), the energy falling, EGRADVEC;
  * silicon: TE, EFERMI equal to the output's "Fermi level" (eV), EGRADVEC.

    tests/launch/gpaw_test.py [--build build-cmake] [--keep] [--gpaw PATH]

Exit status 77 (CTest SKIP) without GPAW (ECCE_GPAW or gpaw on PATH) or the
built binaries.
"""

import argparse
import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tests", "apps"))

import harness  # noqa: E402
from harness import say  # noqa: E402
import packrun  # noqa: E402
from packrun import check, numbers  # noqa: E402

WATER = "O 0.0 0.0 0.1173\nH 0.0 0.7572 -0.4692\nH 0.0 -0.7572 -0.4692\n"
SI = "Si 0.0 0.0 0.0\nSi 1.3575 1.3575 1.3575\n"
CELL = [["0.0", "2.715", "2.715"], ["2.715", "0.0", "2.715"], ["2.715", "2.715", "0.0"]]
BASE = {"Charge": "0", "Category": "DFT", "ES.ChemSys.Multiplicity": "1"}


def findProgram(given):
    for path in (given, os.environ.get("ECCE_GPAW"), shutil.which("gpaw")):
        if path and os.access(path, os.X_OK):
            return path
    return ""


def go(s, work, rundir, name, params, atoms, lattice=None):
    deck, xyz = packrun.makeDeck(work, "GPAW", "gpaw", name, dict(BASE, **params), atoms,
                                 lattice=lattice, basis=False)
    return packrun.run(s, name, "gpaw_es", "GPAW", deck, "gpaw.gpawpy", "gpaw.gpawout", xyz, rundir)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", help="the build tree (default: $ECCE_TEST_BUILD, else build-cmake)")
    ap.add_argument("--keep", action="store_true")
    ap.add_argument("--gpaw", help="the gpaw program")
    args = ap.parse_args()
    build = harness.buildtree.find(args.build)

    program = findProgram(args.gpaw)
    if not program:
        harness.skip("GPAW is not installed (ECCE_GPAW, gpaw on PATH)")
    harness.prerequisites(build, ())

    s = harness.Session(build, "gpaw", {"GPAW": program}, local=True, keep=args.keep)
    os.environ["ECCE_PACK_DIRS"] = packrun.packDirs(s.state, "GPAW")
    os.environ["ECCE_PACK_NO_NETWORK"] = "1"
    work = os.path.join(s.state, "decks")
    rundir = os.path.join(s.state, "run")
    shutil.rmtree(work, ignore_errors=True)
    shutil.rmtree(rundir, ignore_errors=True)
    os.makedirs(work)
    os.makedirs(rundir)
    try:
        if not s.services(True):
            check(False, "services came up")
            return 1
        say("== water in a box, LCAO optimisation")
        done = go(s, work, rundir, "water-opt", {"Theory": "LCAO", "RunType": "Geometry",
                                                  "ES.Theory.GPAW.Vacuum": "3"}, WATER)
        if done:
            calc, url, text = done
            props = s.props(url)
            check({"TE", "GEOMTRACE", "TEVEC", "EGRADVEC"} <= set(props),
                  "TE, GEOMTRACE, TEVEC and EGRADVEC stored (%s)" % props)
            if {"TE", "TEVEC", "GEOMTRACE"} <= set(props):
                steps = numbers(calc, "TEVEC")
                coords = numbers(calc, "GEOMTRACE")
                te = numbers(calc, "TE")
                check(len(steps) >= 2, "TEVEC has one energy per step (%d)" % len(steps))
                check(len(coords) == 9 * len(steps),
                      "GEOMTRACE has 3 atoms x 3 coordinates per step (%d numbers)" % len(coords))
                check(steps and steps[-1] < steps[0], "the energy goes down during the optimisation")
                check(te and steps and abs(te[-1] - steps[-1]) < 1e-8,
                      "TE %s is the last step's energy %s" % (te[-1:], steps[-1:]))
            check("Optimizer converged" in text, "the optimiser converged")

        say("== silicon, PW 300 eV, periodic cell")
        done = go(s, work, rundir, "si-pw", {"Theory": "PW", "RunType": "Energy",
                                              "ES.Theory.GPAW.Cutoff": "300"}, SI, lattice=CELL)
        if done:
            calc, url, text = done
            props = s.props(url)
            check({"TE", "EFERMI", "EGRADVEC"} <= set(props), "TE, EFERMI and EGRADVEC stored (%s)" % props)
            fermi = re.findall(r"^Fermi level:\s+(-?\d+\.\d+)", text, re.M)
            if "EFERMI" in props and check(bool(fermi), "the output prints the Fermi level"):
                got = numbers(calc, "EFERMI")
                check(got and abs(got[-1] - float(fermi[-1])) < 1e-4,
                      "EFERMI %s is the printed Fermi level %s eV" % (got[-1:], fermi[-1]))
    finally:
        rc = packrun.finish(s)
    return rc


if __name__ == "__main__":
    sys.exit(main())
