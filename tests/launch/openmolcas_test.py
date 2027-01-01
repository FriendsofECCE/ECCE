#!/usr/bin/env python3
"""OpenMolcas through the real Launch (#1540): an RHF/ANO-S-MB optimisation of
water and a three-state CASSCF(4,3)/ANO-S-VDZP of formaldehyde with RASSI.

Local data, no data server.  Each input is written by the pack's
ai.openmolcas (as the Calculation Editor does), stored with a new calculation
and run on `localhost` through Launch, gensub (openmolcas_job.py),
eccejobmaster, eccejobstore and eccejobmonitor.  Each must reach "completed":

  * water: TE equal to the output's last "Total SCF energy", GEOMTRACE and
    TEVEC with one frame per step after the first (at least two);
  * formaldehyde: MCSTATES with the three root energies the output prints,
    NOOCC, and EXCIENERGY/EXCIOSC with two excitations (the UV-vis Spectrum).

    tests/launch/openmolcas_test.py [--build build-cmake] [--keep] [--pymolcas PATH]

Exit status 77 (CTest SKIP) without OpenMolcas (ECCE_OPENMOLCAS or pymolcas
on PATH) or the built binaries.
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
H2CO = "C 0.0 0.0 -0.529\nO 0.0 0.0 0.677\nH 0.0 0.935 -1.113\nH 0.0 -0.935 -1.113\n"
BASE = {"Charge": "0", "ES.ChemSys.Multiplicity": "1"}


def findProgram(given):
    for path in (given, os.environ.get("ECCE_OPENMOLCAS"), shutil.which("pymolcas")):
        if path and os.access(path, os.X_OK):
            return path
    return ""


def go(s, work, rundir, name, params, atoms):
    deck, xyz = packrun.makeDeck(work, "OpenMolcas", "openmolcas", name, dict(BASE, **params), atoms)
    return packrun.run(s, name, "openmolcas_es", "OpenMolcas", deck, "openmolcas.molcasin",
                       "openmolcas.molcasout", xyz, rundir)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", help="the build tree (default: $ECCE_TEST_BUILD, else build-cmake)")
    ap.add_argument("--keep", action="store_true")
    ap.add_argument("--pymolcas", help="the OpenMolcas driver")
    args = ap.parse_args()
    build = harness.buildtree.find(args.build)

    program = findProgram(args.pymolcas)
    if not program:
        harness.skip("OpenMolcas is not installed (ECCE_OPENMOLCAS, pymolcas on PATH)")
    harness.prerequisites(build, ())

    s = harness.Session(build, "openmolcas", {"OpenMolcas": program}, local=True, keep=args.keep)
    os.environ["ECCE_PACK_DIRS"] = packrun.packDirs(s.state, "OpenMolcas")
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
        say("== water, RHF/ANO-S-MB optimisation")
        done = go(s, work, rundir, "water-opt", {"Category": "SCF", "Theory": "RHF", "RunType": "Geometry",
                                                  "ES.Theory.OpenMolcas.Basis": "ANO-S-MB"}, WATER)
        if done:
            calc, url, text = done
            props = s.props(url)
            check({"TE", "GEOMTRACE", "TEVEC"} <= set(props), "TE, GEOMTRACE and TEVEC stored (%s)" % props)
            final = re.findall(r"^::\s+Total SCF energy\s+(-?\d+\.\d+)", text, re.M)
            if "TE" in props and check(bool(final), "the output has a Total SCF energy"):
                te = numbers(calc, "TE")
                check(te and abs(te[-1] - float(final[-1])) < 1e-6,
                      "TE %s is the output's last SCF energy %s" % (te[-1:] or "?", final[-1]))
            if {"TEVEC", "GEOMTRACE"} <= set(props):
                steps = numbers(calc, "TEVEC")
                coords = numbers(calc, "GEOMTRACE")
                check(len(steps) >= 2, "TEVEC has one energy per step (%d)" % len(steps))
                check(len(coords) == 9 * len(steps),
                      "GEOMTRACE has 3 atoms x 3 coordinates per step (%d numbers)" % len(coords))
                check(steps[-1] <= steps[0], "the energy goes down during the optimisation")

        say("== formaldehyde, SA-CASSCF(4,3) of three states with RASSI")
        done = go(s, work, rundir, "h2co-cas", {"Category": "Multiconfigurational", "Theory": "CASSCF",
                                                 "RunType": "Energy", "ES.Theory.OpenMolcas.Basis": "ANO-S-VDZP",
                                                 "ES.Theory.CAS.Electrons": "4", "ES.Theory.CAS.Orbitals": "3",
                                                 "ES.Theory.CAS.Roots": "3"}, H2CO)
        if done:
            calc, url, text = done
            props = s.props(url)
            want = {"MCSTATES", "NOOCC", "EXCIENERGY", "EXCIOSC"}
            check(want <= set(props), "MCSTATES, NOOCC, EXCIENERGY and EXCIOSC stored (%s)" % props)
            roots = [float(v) for v in re.findall(r"^::\s+RASSCF root number\s+\d+ Total energy:\s+(-?\d+\.\d+)",
                                                  text, re.M)]
            if "MCSTATES" in props and check(len(roots) == 3, "the output prints three root energies"):
                got = numbers(calc, "MCSTATES")
                check(len(got) >= 3 and all(abs(a - b) < 1e-6 for a, b in zip(got[-3:], roots)),
                      "MCSTATES %s are the printed roots %s" % (got[-3:], roots))
            if "EXCIENERGY" in props:
                check(len([v for v in numbers(calc, "EXCIENERGY") if v > 0]) == 2,
                      "two excitations for the spectrum (%s)" % numbers(calc, "EXCIENERGY"))
    finally:
        rc = packrun.finish(s)
    return rc


if __name__ == "__main__":
    sys.exit(main())
