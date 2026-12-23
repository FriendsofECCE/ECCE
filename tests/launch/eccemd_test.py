#!/usr/bin/env python3
"""ECCE-MD through the real Launch (#1181), local data.

A box of 125 water molecules, NPT, energies every 100 steps and frames every
500: with unequal intervals the frames find their energies by time, and the
table of energies is kept whole.

    tests/launch/eccemd_test.py [--build build-cmake] [--keep]

Exit status 77 (CTest SKIP) in a build without ECCE_OFFER_MD.
"""
import argparse
import os
import sys
from pathlib import Path

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(os.path.dirname(HERE), "md")]

import onejob  # noqa: E402
from onejob import REPO, check, harness, numbers, same  # noqa: E402
import ecce_input_test as md  # noqa: E402

OUT = "eccemd.mdout"
BOX = md.lattice(md.WATER, 3.15, 5)
STEPS, EQUIL, THERMO, FRAMES = 1000, 500, 100, 500
SETTINGS = dict(Ensemble="NPT", Temperature=300, Pressure=1, Cutoff=6, TimeStep=1, Steps=STEPS,
                EquilibrationSteps=EQUIL, ThermoEvery=THERMO, FrameEvery=FRAMES)
ROWS, SHOWN = (EQUIL + STEPS) // THERMO + 1, (EQUIL + STEPS) // FRAMES + 1


def dumped(text):
    """name -> values of the lines of `ecce-results dump`."""
    out = {}
    for line in text.splitlines():
        word = line.split()
        if word and word[0].startswith(("trace/md/", "series/")):
            out[word[0].replace("trace/md/", "")] = [float(v) for v in word[2:]]
    return out


def look(s, build, url):
    onejob.haveProps(s, url, "water", ["TEVEC", "MDPEVEC", "MDKEVEC", "TEMPVEC", "PRESSVEC", "TIMEVEC", "MDVOLVEC",
                                       "MDDENSVEC", "GEOMTRACE", "LATTICEVEC", "FRAMETIME"])
    counts = [len(numbers(url, k)) for k in ("TEVEC", "TIMEVEC", "MDVOLVEC")]
    check(counts == [ROWS] * 3, "water: %d energies, times and volumes" % ROWS, counts)
    check(onejob.frames(url) == SHOWN, "water: %d frames" % SHOWN, onejob.frames(url))
    times, every = numbers(url, "FRAMETIME"), numbers(url, "TIMEVEC")
    check(same(times, every[::FRAMES // THERMO], 1e-6), "water: a frame has the time of its row", (times, every))

    check(same(numbers(url, "MDPRODSTART"), [EQUIL / 1000.0], 1e-9), "water: production starts after the equilibration",
          numbers(url, "MDPRODSTART"))

    trace = dumped(onejob.results(s, build, url, "dump"))
    check(same(trace.get("time", []), times, 1e-6), "water: /trace/md has the time of each frame", trace.get("time"))
    check(len(trace.get("energy", [])) == SHOWN, "water: /trace/md has an energy for each frame", trace.get("energy"))
    cell, atoms = trace.get("cell", []), len(BOX[0])
    check(len(trace.get("coord", [])) == 3 * atoms * SHOWN, "water: all %d atoms in each frame" % atoms,
          len(trace.get("coord", [])))
    check(len(cell) == 9 * SHOWN, "water: a box for each frame", len(cell))
    #  The frames' boxes are those of the table (whatever the unit of either).
    edges, volumes = [abs(cell[i]) for i in range(0, len(cell), 9)], numbers(url, "MDVOLVEC")[::FRAMES // THERMO]
    check(len(edges) == SHOWN == len(volumes) and len(set(volumes)) == SHOWN and
          same([(e / edges[0]) ** 3 for e in edges], [v / volumes[0] for v in volumes], 1e-3),
          "water: the boxes change as the volume does", (edges, volumes))
    kept = [len(v) for k, v in trace.items() if k.startswith("series/") and k.endswith("/value")]
    check(len(kept) >= 5 and set(kept) == {ROWS}, "water: /series has 5 or more entries of %d rows" % ROWS, kept)


def main(args):
    build = harness.buildtree.find(args.build)
    if not onejob.offered(build, "ECCE_OFFER_MD"):
        harness.skip("this build does not offer ECCE-MD (cmake -DECCE_OFFER_MD=ON)")
    harness.prerequisites(build, ())
    s = onejob.bundled(build, "eccemd", "src/md/ecce-md",
                       {"config/ECCE-MD.xml": os.path.join(REPO, "src", "md", "offer", "ECCE-MD.xml")}, args.keep)
    try:
        if not check(s.services(True), "services came up"):
            return 1
        rc, out = s.driver("machines", "ECCE-MD")
        check("localhost" in out.split(), "the Launcher offers localhost with nothing registered", out)
        work, rundir = onejob.folders(s)
        text, err = md.deck(Path(work) / "water", BOX[0], BOX[1], md.MD, **SETTINGS)
        if check(text is not None, "water: ai.eccemd wrote the deck", err):
            url = onejob.run(s, "water", BOX, text, "eccemd_es", "ECCE-MD", "eccemd.mdin", OUT, "FF:BuiltIn", md.MD,
                             work, rundir)
            if url:
                look(s, build, url)
    finally:
        s.stop()
    return onejob.finish()


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", help="the build tree (default: $ECCE_TEST_BUILD, else build-cmake)")
    ap.add_argument("--keep", action="store_true")
    sys.exit(main(ap.parse_args()))
