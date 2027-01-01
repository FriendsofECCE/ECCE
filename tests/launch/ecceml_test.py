#!/usr/bin/env python3
"""MLP with ECCE-ML, the program that comes with ECCE, through the real Launch.

Local data, nothing registered: "ECCE-ML (included)" runs ecce-mlp-driver of
the build on `localhost`.  Each deck is made by the real ai.mlp; its model is
the small made-up MACE model of src/ml/tests/data (H, C, O, Si), given by its
path as a user gives a model file of their own, so no published model is
needed.  Energy (with and without D3), Geometry and Molecular Dynamics of a
silicon cell and the vibrations of a water molecule are created, launched,
followed to "completed", and the stored properties compared with the output.

    tests/launch/ecceml_test.py [--build build-cmake] [--keep]

Exit status 77 (CTest SKIP) in a build without ECCE_BUILD_ML.
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import onejob  # noqa: E402
from onejob import REPO, check, harness, numbers, same, say  # noqa: E402

PARSERS = os.path.join(REPO, "scripts", "parsers")
MODEL = os.path.join(REPO, "src", "ml", "tests", "data", "scalar.model")
OUT = "mlp.mlpout"
EV = 1.0 / 27.211386245988
CELL = [[0, 2.75, 2.75], [2.75, 0, 2.75], [2.75, 2.75, 0]]
SILICON = ([("Si", [0, 0, 0]), ("Si", [1.42, 1.35, 1.40])], CELL)
#  With this made-up model SILICON is already within Fmax 0.01: an optimisation
#  from it stops at its first frame.  This one is pushed off it, so it takes steps.
DISPLACED = ([("Si", [0, 0, 0]), ("Si", [1.25, 1.50, 1.32])], CELL)
WATER = ([("O", [0, 0, 0]), ("H", [0.98, 0.05, 0]), ("H", [-0.2, 0.97, 0.02])], None)


def frag(structure):
    atoms, cell = structure
    rows = ["x", "title:\tmltest", "type:\tmolecule"]
    if cell:
        rows += ["lattice_vectors:"] + [" ".join("%g" % x for x in v) for v in cell]
    rows += ["num_atoms:\t%d" % len(atoms), "atom_info:\tsymbol cart", "atom_list:"]
    return "\n".join(rows + [" %s %.6f %.6f %.6f" % ((a,) + tuple(r)) for a, r in atoms]) + "\n"


def deck(folder, structure, runtype, settings, model, functional=""):
    """The deck ai.mlp writes for ECCE-ML, with the model file given by its path."""
    os.makedirs(folder)
    with open(os.path.join(folder, "x.param"), "w") as h:
        h.write("title:\tmltest\nTheory:\tMACE\nCategory:\tSE\nRunType:\t%s\n"
                "ES.Theory.MLP.Program:\tECCE-ML (included)\nES.Theory.MLP.Device:\tProcessor\n%s" % (runtype, settings))
    with open(os.path.join(folder, "x.frag"), "w") as h:
        h.write(frag(structure))
    with open(os.path.join(folder, "mlp.mlpin"), "w") as h:
        h.write("##MlpHeader##\n##chemsys##\n")
    proc = subprocess.run([sys.executable, os.path.join(PARSERS, "ai.mlp"), "-p", "-f", "-n", "x", "-t", "mlp.mlpin"],
                          cwd=folder, env=dict(os.environ, ECCE_HOME=REPO), stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, universal_newlines=True)
    with open(os.path.join(folder, "mlp.mlpin")) as h:
        text = h.read()
    if proc.returncode or "engine=ecce-ml" not in text.split("\n", 1)[0].split():
        return None, proc.stdout + text[:300]
    own = "model=" + model + (" functional=" + functional if functional else "")
    return re.sub(r"\bmodel=\S+", lambda m: own, text, count=1), proc.stdout


def finalEnergy(text):
    found = re.findall(r"^ECCE-MLP-FINAL\nenergy:\s*(\S+)", text, re.M)
    return float(found[-1]) if found else None


def common(s, url, name, text, more=()):
    onejob.haveProps(s, url, name, ["TE"] + list(more))
    check("ecce-mlp terminated normally" in text, name + ": the program ended normally", text[-300:])
    check("own model file" in text and "Computed on:  the processor" in text,
          name + ": ECCE-ML ran the model file given, on the processor")
    e = finalEnergy(text)
    check(e is not None and same(numbers(url, "TE"), [e * EV], 1e-8),
          name + ": the total energy is that of the output", (numbers(url, "TE"), e))


def energy(s, url, name, text):
    common(s, url, name, text, ["EGRADVEC", "STRESS", "PRESSURE"])
    check("Dispersion:   on" not in text, name + ": no dispersion asked, none added")
    ENERGIES[name] = numbers(url, "TE")


def energyD3(s, url, name, text):
    common(s, url, name, text)
    check("Dispersion:   on, D3(BJ), parameters of PBE" in text, name + ": D3(BJ) with the parameters of PBE")
    plain, d3 = ENERGIES.get("silicon-energy", []), numbers(url, "TE")
    check(plain and d3 and d3[0] < plain[0], name + ": D3 lowers the energy", (plain, d3))


def geometry(s, url, name, text):
    common(s, url, name, text, ["GEOMTRACE", "TEVEC", "LATTICEVEC", "EGRADVEC"])
    check("Optimisation converged" in text, name + ": the optimisation converged")
    steps, energies = onejob.frames(url), numbers(url, "TEVEC")
    check(steps > 1 and len(energies) == steps and len(numbers(url, "LATTICEVEC")) == 9 * steps,
          "%s: %d frames, each with its energy and cell" % (name, steps), (energies, len(numbers(url, "LATTICEVEC"))))
    check(energies and energies[-1] < energies[0], name + ": the energy went down", energies)


def geometryMinimal(s, url, name, text):
    """Converged at its first frame: that frame is stored as the trace (the final
    structure), but a one-step GEOMTRACE is left out of the property list, as
    for every code (PropertyTask::propertyNames)."""
    common(s, url, name, text, ["TEVEC", "LATTICEVEC", "EGRADVEC"])
    check("Optimisation converged" in text, name + ": the optimisation converged")
    trace = numbers(url, "GEOMTRACE")
    check(onejob.frames(url) == 1 and len(numbers(url, "TEVEC")) == 1 and len(numbers(url, "LATTICEVEC")) == 9,
          name + ": one frame stored, with its energy and cell", (onejob.frames(url), numbers(url, "TEVEC")))
    bond = [b - a for a, b in zip(trace[:3], trace[3:])]
    check(len(trace) == 6 and same(bond, SILICON[0][1][1], 1e-5), name + ": the stored frame is the structure given", trace)


def vibration(s, url, name, text):
    common(s, url, name, text, ["VIBFREQ", "VIB"])
    freq = numbers(url, "VIBFREQ")
    printed = [float(v) for v in re.findall(r"^mode \d+ (\S+)$", text, re.M)]
    check(len(freq) == 9 and same(freq, printed, 1e-3), name + ": 9 modes, those of the output", (freq, printed))


def dynamics(s, url, name, text):
    onejob.haveProps(s, url, name, ["GEOMTRACE", "TEVEC", "TIMEVEC", "LATTICEVEC", "MDPEVEC", "MDKEVEC", "TEMPVEC",
                                    "MDTEMPAVG"])
    check("ecce-mlp terminated normally" in text and "MD finished" in text, name + ": the dynamics ended normally",
          text[-300:])
    times, te = numbers(url, "TIMEVEC"), numbers(url, "TEVEC")
    pe, ke = numbers(url, "MDPEVEC"), numbers(url, "MDKEVEC")
    check(len(times) == 5 and abs(times[-1] - 0.02) < 1e-9 and onejob.frames(url) == 5,
          name + ": 5 frames, the last at 0.02 ps", times)
    check(len(te) == len(pe) == len(ke) == 5 and all(abs(t - p - k) < 1e-6 for t, p, k in zip(te, pe, ke)),
          name + ": per frame TEVEC = MDPEVEC + MDKEVEC", (te, pe, ke))
    check("WARNING: the temperature reached" not in text, name + ": the temperature stayed sensible")


ENERGIES = {}
MD = ("ES.Runtype.MD.Ensemble:\tNVT\nES.Runtype.MD.Steps:\t40\nES.Runtype.MD.Every:\t10\n"
      "ES.Runtype.MD.TimeStep:\t0.5\nES.Runtype.MD.Temperature:\t300\n")
#  name -> structure, run type, settings, functional, what to check.
JOBS = [
    ("silicon-energy", SILICON, "Energy", "", "", energy),
    ("silicon-energy-d3", SILICON, "Energy", "ES.Theory.MLP.Dispersion:\t1\n", "pbe", energyD3),
    ("silicon-geometry", DISPLACED, "Geometry", "ES.Runtype.GeomOpt.Fmax:\t0.001\n", "", geometry),
    ("silicon-geometry-minimal", SILICON, "Geometry", "ES.Runtype.GeomOpt.Fmax:\t0.01\n", "", geometryMinimal),
    ("water-vibration", WATER, "Vibration", "", "", vibration),
    ("silicon-md", SILICON, "Molecular Dynamics", MD, "", dynamics),
]


def main():
    if not onejob.offered(args.build, "ECCE_BUILD_ML"):
        harness.skip("this build has no ECCE-ML (cmake -DECCE_BUILD_ML=ON)")
    harness.prerequisites(args.build, ())
    s = onejob.bundled(args.build, "ecceml", "ecce-mlp-driver", {}, args.keep)
    try:
        if not check(s.services(True), "services came up"):
            return 1
        work, rundir = onejob.folders(s)
        #  A folder of its own, as a user keeps a model file.
        models = os.path.join(s.state, "models")
        os.makedirs(models, exist_ok=True)
        model = os.path.join(models, "own.model")
        shutil.copy(MODEL, model)
        gui = os.path.join(work, "settings")
        with open(gui, "w") as h:
            #  What the Calculation Editor stores: Launch reads it to know that
            #  ECCE's own program runs, which needs no registration.
            h.write("ES.Theory.MLP.Program|ECCE-ML (included)||1|1|menu_input\n")
        for name, structure, runtype, settings, functional, look in JOBS:
            say("--- " + name)
            text, said = deck(os.path.join(work, name), structure, runtype, settings, model, functional)
            if not check(text is not None, name + ": ai.mlp wrote the deck for ECCE-ML", said):
                continue
            url = run(s, name, structure, text, runtype, work, rundir, gui)
            if url:
                look(s, url, name, onejob.output(url, OUT))
    finally:
        s.stop()
    return onejob.finish()


def run(s, name, structure, text, runtype, work, rundir, gui):
    """onejob.run with the Calculation Editor's settings stored too."""
    atoms, cell = structure
    path, xyz = os.path.join(work, name + ".deck"), os.path.join(work, name + ".xyz")
    with open(path, "w") as h:
        h.write(text)
    with open(xyz, "w") as h:
        h.write("%d\n%s\n" % (len(atoms), 'Lattice="%s"' % " ".join("%.8f" % x for v in cell for x in v)
                              if cell else name))
        for a, r in atoms:
            h.write("%s %.6f %.6f %.6f\n" % ((a,) + tuple(r)))
    url, out = s.create(name, "mlp_es", path, "mlp.mlpin", rundir,
                        extra=("procs=2", "code=MLP", "xyz=" + xyz, "theory=SE:MACE", "runtype=" + runtype,
                               "gui=" + gui))
    if not check(url is not None, name + " created", out):
        return None
    rc, out = s.launch(url)
    say("\n".join("  | " + line for line in out.strip().splitlines()[-4:]))
    if not check(rc == 0, name + ": Launch ran to the end", out[-2000:]):
        return None
    state = s.waitState(url, seconds=600)
    if not check(state == "completed", "%s reached completed (last: %s)" % (name, state)):
        say(s.driver("reason", url)[1])
        say(onejob.output(url, OUT)[-1500:] if os.path.exists(
            os.path.join(onejob.calcDir(url), "Outputs", OUT)) else "(no output stored)")
        return None
    time.sleep(2)
    check(os.path.exists(os.path.join(onejob.calcDir(url), "Outputs", OUT)), name + ": the output was stored")
    return url


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", help="the build tree (default: $ECCE_TEST_BUILD, else build-cmake)")
    ap.add_argument("--keep", action="store_true")
    args = ap.parse_args()
    args.build = harness.buildtree.find(args.build)
    sys.exit(main())
