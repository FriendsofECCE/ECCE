#!/usr/bin/env python3
"""ECCE-PW through the real Launch (#1189), local data.

Silicon with its band structure, then two displaced atoms relaxed: each created,
launched and followed to "completed", and the stored properties compared with
the output the program left.

    tests/launch/eccepw_test.py [--build build-cmake] [--keep]

Exit status 77 (CTest SKIP) in a build without ECCE_OFFER_PW.
"""
import argparse
import os
import re
import sys
from pathlib import Path

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(os.path.dirname(HERE), "pw")]

import onejob  # noqa: E402
from onejob import REPO, check, harness, numbers, same, say  # noqa: E402
import ecce_input_test as pw  # noqa: E402

OUT = "eccepw.epwout"
GRID = {"Theory.ECCEPW.CutoffLevel": "Own value", "Theory.PW.EcutWfc": 24,
        "Theory.PW.KPointScheme": "Monkhorst-Pack grid", "Theory.PW.KPointsNk1": 2,
        "Theory.PW.KPointsNk2": 2, "Theory.PW.KPointsNk3": 2}
MOVED = ([("Si", [0.05, 0, 0]), ("Si", [1.3665] * 3)], pw.SI[1])
#  name -> structure, run type, settings
JOBS = {"si-bands": (pw.SI, "Energy", dict(GRID, **{"Runtype.ECCEPW.Bands": 1, "Runtype.ECCEPW.BandSteps": 5})),
        "si-relax": (MOVED, "Geometry", GRID)}


def printed(form, text):
    return [float(v) for v in re.findall(form, text, re.M)]


def deck(work, name):
    structure, runtype, settings = JOBS[name]
    return pw.deck(Path(work) / name, structure, runtype, settings)


def common(s, url, name, text):
    onejob.haveProps(s, url, name, ["TE", "EWVEC", "KPOINTS", "KEIGEN", "ETIME"])
    check(same(numbers(url, "TE"), printed(r"^  TOTAL ENERGY +(\S+)", text)[-1:], 1e-6),
          name + ": the total energy is that of the output", numbers(url, "TE"))


def bands(s, url, name, text):
    common(s, url, name, text)
    onejob.haveProps(s, url, name, ["BANDS", "BANDPATH", "BANDFILL", "BANDGAP"])
    check(same(numbers(url, "BANDGAP"), printed(r"^  band gap +(\S+)", text), 1e-4), name + ": the gap on the path",
          numbers(url, "BANDGAP"))
    check(numbers(url, "BANDFILL") == [4], name + ": four filled bands", numbers(url, "BANDFILL"))
    part = text[text.index("\nBand structure:"):text.index("\nEnd of band structure")]
    levels = [float(v) for row in re.findall(r"^ +(-?\d+\.\d{5}(?: +-?\d+\.\d{5})*)$", part, re.M) for v in row.split()]
    points = re.findall(r"^path +\d+ +\S+ +\S+ +\S+ +\S+ +(\S+)$", text, re.M)
    check(same(numbers(url, "BANDS"), levels, 1e-4) and len(levels) % len(points) == 0,
          "%s: %d levels at %d points" % (name, len(levels), len(points)), len(numbers(url, "BANDS")))
    labels = re.search(r'rowLabels="([^"]*)"', onejob.stored(url, "BANDPATH"))
    check(labels and labels.group(1).split() == points, name + ": the labels of the path", labels and labels.group(1))


def relaxation(s, url, name, text):
    common(s, url, name, text)
    onejob.haveProps(s, url, name, ["TEVEC", "GEOMTRACE", "LATTICEVEC", "EGRADVEC"])
    steps = len(re.findall(r"^Relaxation step +\d+ +accepted$", text, re.M))
    energies = numbers(url, "TEVEC")
    check(steps > 1 and onejob.frames(url) == steps and len(energies) == steps,
          "%s: %d frames, each with its energy" % (name, steps), (onejob.frames(url), energies))
    check(energies and energies[-1] < energies[0], name + ": the energy went down", energies)
    shown = onejob.results(s, args.build, url)
    check("trace optimization: %d points, energy" % steps in shown and re.search("trace optimization:.*, cell", shown),
          name + ": results.h5 has the frames with their cell", shown)


def main():
    if not onejob.offered(args.build, "ECCE_OFFER_PW"):
        harness.skip("this build does not offer ECCE-PW (cmake -DECCE_OFFER_PW=ON)")
    harness.prerequisites(args.build, ())
    packs = [d for d in os.environ.get("ECCE_PACK_DIRS", "").split(os.pathsep) if d]
    if not check(any(os.path.isdir(os.path.join(d, "ECCE-PW")) for d in packs), "the ECCE-PW pack is in ECCE_PACK_DIRS",
                 packs):
        return 1
    s = onejob.bundled(args.build, "eccepw", "src/pw/ecce-pw",
                       {"pseudodojo": os.path.join(REPO, "third_party", "pseudodojo")}, args.keep)
    try:
        if not check(s.services(True), "services came up"):
            return 1
        rc, out = s.driver("machines", "ECCE-PW")
        check("localhost" in out.split(), "the Launcher offers localhost with nothing registered", out)
        work, rundir = onejob.folders(s)
        for name, look in (("si-bands", bands), ("si-relax", relaxation)):
            say("--- " + name)
            text, err = deck(work, name)
            if not check(text is not None, name + ": ai.eccepw wrote the deck", err):
                continue
            structure, runtype, _ = JOBS[name]
            url = onejob.run(s, name, structure, text, "eccepw_es", "ECCE-PW", "eccepw.epwin", OUT, "PW:PW", runtype,
                             work, rundir)
            if url:
                look(s, url, name, onejob.output(url, OUT))
    finally:
        s.stop()
    return onejob.finish()


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", help="the build tree (default: $ECCE_TEST_BUILD, else build-cmake)")
    ap.add_argument("--keep", action="store_true")
    args = ap.parse_args()
    args.build = harness.buildtree.find(args.build)
    sys.exit(main())
