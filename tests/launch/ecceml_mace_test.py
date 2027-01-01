#!/usr/bin/env python3
"""MLP with ECCE-ML and the published model medium-mpa-0, through the real Launch.

As tests/launch/ecceml_test.py, but with the default model of the Calculation
Editor instead of the small made-up one, so the numbers must be chemistry:
the Energy and Geometry of a water molecule (the energy falls, the angle and
bond length come out near those of water) and a short Molecular Dynamics run
of a silicon cell, its frames stored.  Nothing is downloaded: the model file
must already be where ECCE-ML looks for it (~/.cache/mace, as mace-torch
keeps it).

    tests/launch/ecceml_mace_test.py [--build build-cmake] [--keep]

Exit status 77 (CTest SKIP) without ECCE_BUILD_ML or without the model file.
"""
import argparse
import math
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import onejob  # noqa: E402
from onejob import check, harness, numbers, same, say  # noqa: E402
from ecceml_test import EV, OUT, deck, finalEnergy, run  # noqa: E402

MODEL = "medium-mpa-0"
#  The names src/ml/published.cpp looks for, in the folders it looks in.
FILES = ("macempa0mediummodel", "mace-mpa-0-medium.model")
#  Bent and stretched, so the optimisation has work to do (98.6 deg, 1.00-1.05 A).
WATER = ([("O", [0, 0, 0]), ("H", [1.05, 0, 0]), ("H", [-0.15, 0.99, 0])], None)
A = 5.43
SILICON = ([("Si", [x * A, y * A, z * A]) for x, y, z in
            [(0, 0, 0), (0, .5, .5), (.5, 0, .5), (.5, .5, 0),
             (.25, .25, .25), (.25, .75, .75), (.75, .25, .75), (.75, .75, .25)]],
           [[A, 0, 0], [0, A, 0], [0, 0, A]])
STEPS, EVERY, DT = 200, 20, 1.0


def modelFile():
    folders = [os.environ.get("ECCE_ML_MODELS", "")]
    if os.environ.get("XDG_CACHE_HOME"):
        folders.append(os.path.join(os.environ["XDG_CACHE_HOME"], "mace"))
    folders.append(os.path.expanduser("~/.cache/mace"))
    for d in filter(None, folders):
        for f in FILES:
            if os.path.isfile(os.path.join(d, f)):
                return os.path.join(d, f)
    return None


def published(url, name, text, more=()):
    """What every run of the published model must show and store."""
    onejob.haveProps(SESSION[0], url, name, ["TE"] + list(more))
    check("ecce-mlp terminated normally" in text, name + ": the program ended normally", text[-300:])
    check(re.search(r"^Model:\s+MACE %s$" % re.escape(MODEL), text, re.M) and "own model file" not in text
          and re.search(r"^Licence:\s+MIT$", text, re.M) and "Computed on:  the processor" in text,
          name + ": ECCE-ML ran the published model " + MODEL + " on the processor", text[:1500])
    e = finalEnergy(text)
    check(e is not None and same(numbers(url, "TE"), [e * EV], 1e-8),
          name + ": the total energy is that of the output", (numbers(url, "TE"), e))


def lastFrame(url):
    steps = re.findall(r"<step [^>]*>(.*?)</step>", onejob.stored(url, "GEOMTRACE"), re.S)
    if not steps:
        return []
    v = [float(x) for x in re.findall(r"[-+]?\d+\.\d+(?:[eE][-+]?\d+)?", steps[-1])]
    return [v[i:i + 3] for i in range(0, len(v) - len(v) % 3, 3)]


ENERGIES = {}


def energy(url, name, text):
    published(url, name, text, ["EGRADVEC"])
    ENERGIES[name] = numbers(url, "TE")


def geometry(url, name, text):
    published(url, name, text, ["GEOMTRACE", "TEVEC", "EGRADVEC"])
    check("Optimisation converged" in text, name + ": the optimisation converged")
    steps, energies = onejob.frames(url), numbers(url, "TEVEC")
    check(steps > 1 and len(energies) == steps, "%s: %d frames, each with its energy" % (name, steps), energies)
    start = ENERGIES.get("water-energy", [])
    check(energies and energies[-1] < energies[0] and start and numbers(url, "TE")[0] < start[0],
          name + ": the energy fell below that of the starting structure", (start, energies))
    xyz = lastFrame(url)
    if not check(len(xyz) == 3, name + ": the last frame has three atoms", xyz):
        return
    o, h1, h2 = xyz
    d1, d2 = math.dist(o, h1), math.dist(o, h2)
    cos = sum((a - c) * (b - c) for a, b, c in zip(h1, h2, o)) / (d1 * d2)
    angle = math.degrees(math.acos(max(-1.0, min(1.0, cos))))
    check(100 <= angle <= 110, name + ": H-O-H %.1f deg, in 100-110" % angle, xyz)
    check(0.95 <= d1 <= 1.00 and 0.95 <= d2 <= 1.00, name + ": O-H %.3f and %.3f A, in 0.95-1.00" % (d1, d2), xyz)


def dynamics(url, name, text):
    onejob.haveProps(SESSION[0], url, name, ["GEOMTRACE", "TEVEC", "TIMEVEC", "LATTICEVEC", "MDPEVEC", "MDKEVEC",
                                             "TEMPVEC", "MDTEMPAVG"])
    check("ecce-mlp terminated normally" in text and "MD finished" in text, name + ": the dynamics ended normally",
          text[-300:])
    check(re.search(r"^Model:\s+MACE %s$" % re.escape(MODEL), text, re.M), name + ": the published model ran")
    n = STEPS // EVERY + 1
    times, te = numbers(url, "TIMEVEC"), numbers(url, "TEVEC")
    pe, ke = numbers(url, "MDPEVEC"), numbers(url, "MDKEVEC")
    check(len(times) == n and abs(times[-1] - STEPS * DT / 1000) < 1e-9 and onejob.frames(url) == n,
          "%s: %d frames, the last at %g ps" % (name, n, STEPS * DT / 1000), times)
    check(len(numbers(url, "LATTICEVEC")) == 9 * n and len(lastFrame(url)) == 8,
          name + ": each frame has the cell and the 8 atoms", len(numbers(url, "LATTICEVEC")))
    check(len(te) == len(pe) == len(ke) == n and all(abs(t - p - k) < 1e-6 for t, p, k in zip(te, pe, ke)),
          name + ": per frame TEVEC = MDPEVEC + MDKEVEC", (te, pe, ke))
    check("WARNING: the temperature reached" not in text, name + ": the temperature stayed sensible")


SESSION = [None]
MD = ("ES.Runtype.MD.Ensemble:\tNVT\nES.Runtype.MD.Steps:\t%d\nES.Runtype.MD.Every:\t%d\n"
      "ES.Runtype.MD.TimeStep:\t%g\nES.Runtype.MD.Temperature:\t300\n" % (STEPS, EVERY, DT))
JOBS = [
    ("water-energy", WATER, "Energy", "", energy),
    ("water-geometry", WATER, "Geometry", "ES.Runtype.GeomOpt.Fmax:\t0.01\n", geometry),
    ("silicon-md", SILICON, "Molecular Dynamics", MD, dynamics),
]


def main():
    if not onejob.offered(args.build, "ECCE_BUILD_ML"):
        harness.skip("this build has no ECCE-ML (cmake -DECCE_BUILD_ML=ON)")
    found = modelFile()
    if not found:
        harness.skip("the model file of %s is not in ~/.cache/mace (nothing is downloaded)" % MODEL)
    say("model file: " + found)
    harness.prerequisites(args.build, ())
    s = onejob.bundled(args.build, "ecceml-mace", "ecce-mlp-driver", {}, args.keep)
    SESSION[0] = s
    try:
        if not check(s.services(True), "services came up"):
            return 1
        work, rundir = onejob.folders(s)
        gui = os.path.join(work, "settings")
        with open(gui, "w") as h:
            h.write("ES.Theory.MLP.Program|ECCE-ML (included)||1|1|menu_input\n")
        for name, structure, runtype, settings, look in JOBS:
            say("--- " + name)
            text, said = deck(os.path.join(work, name), structure, runtype, settings, MODEL)
            if not check(text is not None, name + ": ai.mlp wrote the deck for ECCE-ML", said):
                continue
            url = run(s, name, structure, text, runtype, work, rundir, gui)
            if url:
                look(url, name, onejob.output(url, OUT))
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
