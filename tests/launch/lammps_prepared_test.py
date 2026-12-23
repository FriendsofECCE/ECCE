#!/usr/bin/env python3
"""A system prepared for GROMACS, run by LAMMPS through the real Launch (#1482).

The water box of tests/lammps/fixtures, theory "Molecular": the calculation is
created with one oxygen atom, and after Launch it holds the prepared molecules;
it runs to "completed" with its energies and frames stored.

    tests/launch/lammps_prepared_test.py [--build build-cmake] [--keep]

Exit status 77 (CTest SKIP) without lmp or the LAMMPS pack.
"""
import argparse
import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(os.path.dirname(HERE), "lammps")]

import onejob  # noqa: E402
from onejob import REPO, check, harness, numbers, same  # noqa: E402
import systems  # noqa: E402

FIXTURES = os.path.join(REPO, "tests", "lammps", "fixtures", "molecules")
OUT, MD = "lammps.lmpout", "Molecular Dynamics"
SHOWN = ([("O", [0.0, 0.0, 0.0])], None)       # what the calculation has before
SETTINGS = dict(Ensemble="NVT", Temperature=300, TimeStep=1, Steps=200, ThermoEvery=50, FrameEvery=50)


def prepared(work):
    """A folder as a finished GROMACS run leaves it."""
    folder = os.path.join(work, "gromacs")
    os.makedirs(folder)
    shutil.copy(os.path.join(FIXTURES, "water.top"), os.path.join(folder, "topol.top"))
    shutil.copy(os.path.join(FIXTURES, "water.gro"), os.path.join(folder, "confout.gro"))
    return folder


def groAtoms():
    """(symbols, places in Angstrom, edge) of the fixture."""
    with open(os.path.join(FIXTURES, "water.gro")) as h:
        lines = h.read().splitlines()
    rows = lines[2:2 + int(lines[1])]
    return ([r[10:15].strip()[0] for r in rows], [[10 * float(r[20 + 8 * i:28 + 8 * i]) for i in range(3)] for r in rows],
            10 * float(lines[2 + len(rows)].split()[0]))


def holdsPrepared(mvm):
    """The atoms of the .mvm text are those of the .gro, up to the periodic box."""
    symbols, places, edge = groAtoms()
    rows = [r.split() for r in re.findall(r"^[A-Z][a-z]? +-?\d+\.\d+.*$", mvm.partition("atom_list:")[2], re.M)]
    check("num_atoms: %d\n" % len(places) in mvm and len(rows) == len(places),
          "water: the calculation holds the %d prepared atoms" % len(places), (len(rows), mvm[:300]))
    check("num_bonds: %d\n" % (2 * len(places) // 3) in mvm, "water: and their bonds", re.findall("num_bonds.*", mvm))
    check([r[0] for r in rows] == symbols, "water: the elements in their order")
    off = [abs((float(x) - y + edge / 2) % edge - edge / 2) for r, place in zip(rows, places) for x, y in zip(r[1:4], place)]
    check(off and max(off) < 1e-3, "water: each atom at its place", off and max(off))
    cell = re.search(r"lattice_vectors:\s*(\S+) ", mvm)
    check(cell and abs(float(cell.group(1)) - edge) < 1e-3, "water: the cell of the preparation", cell and cell.group(1))


def main(args):
    build = harness.buildtree.find(args.build)
    lmp = shutil.which("lmp")
    if not lmp:
        harness.skip("lmp (LAMMPS) is not installed")
    if not shutil.which("mpirun"):
        harness.skip("mpirun is not installed")
    dirs = [d for d in os.environ.get("ECCE_PACK_DIRS", "").split(os.pathsep) if d]
    if not any(os.path.isdir(os.path.join(d, "LAMMPS")) for d in dirs):
        harness.skip("the LAMMPS pack is not installed in ECCE_PACK_DIRS")
    harness.prerequisites(build, ())
    s = harness.Session(build, "lammpsprep", {"LAMMPS": lmp}, local=True, keep=args.keep)
    try:
        if not check(s.services(True), "services came up"):
            return 1
        work, rundir = onejob.folders(s)
        text, err = systems.deck(os.path.join(work, "water"), SHOWN[0], SHOWN[1], MD, theory="Molecular",
                                 PreparedSystem=prepared(work), **SETTINGS)
        if not check(text is not None, "water: ai.lammps wrote the deck", err):
            return 1
        url = onejob.run(s, "water", SHOWN, text, "lammps_es", "LAMMPS", "lammps.lmpin", OUT, "FF:Molecular", MD,
                         work, rundir)
        if not url:
            return 1
        with open(os.path.join(onejob.calcDir(url), "Parameters", "chemsys.mvm")) as h:
            holdsPrepared(h.read())
        rows = systems.thermo(onejob.output(url, OUT))
        onejob.haveProps(s, url, "water", ["TE", "TEVEC", "MDPEVEC", "MDKEVEC", "TEMPVEC", "PRESSVEC", "TIMEVEC",
                                           "GEOMTRACE", "LATTICEVEC", "FRAMETIME"])
        check(len(rows) == 5 and same(numbers(url, "TEMPVEC"), [r["Temp"] for r in rows], 1e-3),
              "water: the temperatures are those of the output", (len(rows), numbers(url, "TEMPVEC")))
        check(len(numbers(url, "TEVEC")) == 5, "water: five energies", numbers(url, "TEVEC"))
        #  One line of three numbers for each atom of each frame.
        places = len(numbers(url, "GEOMTRACE"))
        check(onejob.frames(url) == 5 and places == 5 * 3 * len(groAtoms()[0]), "water: five frames of all atoms",
              (onejob.frames(url), places))
        shown = onejob.results(s, build, url)
        check("trace md: 5 points, energy, cell, time" in shown, "water: results.h5 has the frames", shown)
    finally:
        s.stop()
    return onejob.finish()


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", help="the build tree (default: $ECCE_TEST_BUILD, else build-cmake)")
    ap.add_argument("--keep", action="store_true")
    status = main(ap.parse_args())
    sys.exit(1 if onejob.failures else status)
