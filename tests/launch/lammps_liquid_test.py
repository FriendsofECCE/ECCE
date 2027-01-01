#!/usr/bin/env python3
"""The two commonest LAMMPS cases of a class, through the real Launch (9.8.0).

A box of 500 SPC/E waters built in ECCE (theory Molecular, "a box of molecules",
OPLS-AA, no GROMACS needed):

  * liquid: minimise, 2 ps NVT, then 20 ps NPT at 300 K and 1 bar; the stored
    energies, temperature, density, MSD and frames, and the MD Analysis a
    student opens next (ecce-gmxanalysis groups, rdf O-O, density along z);
  * minimisation of the same box: the energy goes down, the force is stored.

Each number is held to what water is, not to an earlier run: density
1000 +- 60 kg/m^3, temperature 300 +- 15 K, the O-O peak at 0.26-0.30 nm with
about four neighbours. Analyses that GROMACS offers and a LAMMPS run does not
are printed as "gap" lines; they do not fail the test.

    tests/launch/lammps_liquid_test.py [--build build-cmake] [--keep]

Exit status 77 (CTest SKIP) without lmp, mpirun or the LAMMPS pack.
"""
import argparse
import json
import os
import re
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(os.path.dirname(HERE), "lammps")]

import onejob  # noqa: E402
from onejob import REPO, check, harness, numbers, say  # noqa: E402
import systems  # noqa: E402

CLI = os.path.join(REPO, "scripts", "ecce_gmxanalysis.py")
OUT, MD, MIN = "lammps.lmpout", "Molecular Dynamics", "Geometry"
SHOWN = ([("O", [0.0, 0.0, 0.0])], None)       # what the calculation has before
WATERS = 500
BOX = dict(theory="Molecular", SystemSource="a box of molecules", BoxForceField="oplsaa", BoxWater="spce",
           BoxKind1="water", BoxN1=WATERS, Cutoff=9, TailCorrection=1)
LIQUID = dict(StageMinimise=1, StageEquilibrate=1, EquilibrationEnsemble="NVT", EquilibrationSteps=1000,
              Ensemble="NPT", Temperature=300, Pressure=1, TimeStep=2, Steps=10000, ThermoEvery=100,
              FrameEvery=200)
MINIMISE = dict(ThermoEvery=10, FrameEvery=10)
gaps = []


def gap(what):
    say("  gap  " + what)
    gaps.append(what)


def cli(env, calc, *args):
    r = subprocess.run([sys.executable, CLI, calc] + list(args) + ["--json"], env=env,
                       stdout=subprocess.PIPE, stderr=subprocess.PIPE, universal_newlines=True, timeout=600)
    try:
        return r.returncode, json.loads(r.stdout.strip().splitlines()[-1])
    except Exception:
        return r.returncode, {"error": (r.stdout + r.stderr)[-1500:]}


def summary(res, name):
    return next((x.get("value") for x in res.get("summary", []) if x.get("name") == name), None)


def heldAtoms(url, name):
    with open(os.path.join(onejob.calcDir(url), "Parameters", "chemsys.mvm")) as h:
        mvm = h.read()
    check("num_atoms: %d\n" % (3 * WATERS) in mvm, "%s: the calculation holds the %d built atoms" % (name, 3 * WATERS),
          re.findall("num_atoms.*", mvm))


def production(url, key):
    """The values of a per-step property from production on."""
    start = numbers(url, "MDPRODSTART")
    time, values = numbers(url, "TIMEVEC"), numbers(url, key)
    if not start or len(time) != len(values):
        return values
    return [v for t, v in zip(time, values) if t >= start[0] - 1e-9]


def mean(v):
    return sum(v) / len(v) if v else float("nan")


def liquid(s, env, work, rundir):
    say("--- water, minimised, NVT, then NPT at 300 K")
    text, err = systems.deck(os.path.join(work, "liquid"), SHOWN[0], SHOWN[1], MD, **dict(BOX, **LIQUID))
    if not check(text is not None, "liquid: ai.lammps wrote the deck", err):
        return
    check("not as asked" not in text, "liquid: every water packed")
    url = onejob.run(s, "liquid", SHOWN, text, "lammps_es", "LAMMPS", "lammps.lmpin", OUT, "FF:Molecular", MD,
                     work, rundir, seconds=1200)
    if not url:
        return
    heldAtoms(url, "liquid")
    calc = onejob.calcDir(url)
    want = ["TE", "TEVEC", "MDPEVEC", "MDKEVEC", "TEMPVEC", "PRESSVEC", "TIMEVEC", "MDVOLVEC", "MDDENSVEC",
            "GEOMTRACE", "LATTICEVEC", "FRAMETIME", "MDPRODSTART", "MDMSD"]
    onejob.haveProps(s, url, "liquid", want)
    if "MDSPEED" not in s.props("file://" + calc):
        gap("liquid: no speed distribution (MDSPEED): the dump has no velocities")
    start = numbers(url, "MDPRODSTART")
    check(start and abs(start[0] - 2.0) < 1e-6, "liquid: production starts after the 2 ps NVT", start)
    density, temp = production(url, "MDDENSVEC"), production(url, "TEMPVEC")
    check(len(density) >= 50 and 940 < mean(density) < 1060, "liquid: density %.0f kg/m^3 over %d rows"
          % (mean(density), len(density)))
    check(len(temp) >= 50 and 285 < mean(temp) < 315, "liquid: temperature %.1f K" % mean(temp))
    check(onejob.frames(url) >= 50, "liquid: the frames are stored (%d)" % onejob.frames(url))
    msd = re.findall(r"[-+]?\d+\.?\d*(?:[eE][-+]?\d+)?", onejob.stored(url, "MDMSD").rpartition(";")[2])
    check(len(msd) > 3 and float(msd[-1]) > float(msd[0]) > 0, "liquid: the MSD grows", msd[:3] + msd[-2:])

    say("--- MD Analysis of the liquid")
    rc, groups = cli(env, calc, "groups")
    check(rc == 0 and "error" not in groups, "groups ran", groups.get("error"))
    say("  groups: %s" % json.dumps({k: v for k, v in groups.items() if k not in ("commands", "notes")})[:600])
    rc, rdf = cli(env, calc, "rdf", "--ref", "element:O", "--sel", "element:O")
    if check(rc == 0 and "series" in rdf, "rdf O-O ran", rdf.get("error")):
        peak, cn = summary(rdf, "first peak position"), summary(rdf, "coordination number (to the first minimum)")
        peak = peak / 10 if peak and peak > 1 else peak        # Angstrom or nm
        check(peak and 0.26 < peak < 0.30 and cn and 3.5 < cn < 6.0,
              "O-O first peak %s nm, coordination number %s" % (peak, cn))
        say("  rdf: %s; %s" % (rdf.get("commands", [""])[-1:], rdf.get("notes")))
    rc, dens = cli(env, calc, "density", "--group", "element:O", "--axis", "z")
    check(rc == 0 and "series" in dens, "density profile along z ran", dens.get("error"))
    for analysis, extra in (("energy", []), ("hbond", ["--ref", "element:O"]), ("gyrate", ["--group", "all"]),
                            ("rms", ["--group", "element:O"]), ("residence", ["--ref", "element:O", "--sel", "element:O"]),
                            ("viscosity", [])):
        rc, res = cli(env, calc, analysis, *extra)
        if rc or "error" in res:
            gap("liquid: ecce-gmxanalysis %s: %s" % (analysis, str(res.get("error", ""))[:200]))
        else:
            say("  ok   %s ran" % analysis)


def minimise(s, work, rundir):
    say("--- the same box, minimised")
    text, err = systems.deck(os.path.join(work, "minimise"), SHOWN[0], SHOWN[1], MIN, **dict(BOX, **MINIMISE))
    if not check(text is not None, "minimise: ai.lammps wrote the deck", err):
        return
    url = onejob.run(s, "minimise", SHOWN, text, "lammps_es", "LAMMPS", "lammps.lmpin", OUT, "FF:Molecular", MIN,
                     work, rundir)
    if not url:
        return
    heldAtoms(url, "minimise")
    onejob.haveProps(s, url, "minimise", ["TE", "TEVEC", "MDPEVEC", "GEOMTRACE", "LATTICEVEC", "FMAX"])
    rows = systems.thermo(onejob.output(url, OUT))
    check(len(rows) > 2 and rows[-1]["PotEng"] < rows[0]["PotEng"], "minimise: the energy went down",
          rows and (rows[0].get("PotEng"), rows[-1].get("PotEng")))
    te = numbers(url, "TEVEC")
    check(len(te) > 2 and te[-1] < te[0], "minimise: the stored energies go down", te[:2] + te[-1:])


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
    s = harness.Session(build, "lammpsliquid", {"LAMMPS": lmp}, local=True, keep=args.keep)
    # The job script runs $ECCE_HOME/bin/mdanalysis for the MSD, as an installed ECCE has it.
    mda = harness.buildtree.exe(os.path.join(build, "mdanalysis"))
    if os.access(mda, os.X_OK):
        harness.link(mda, os.path.join(s.home, "bin", "mdanalysis"))
    try:
        if not check(s.services(True), "services came up"):
            return 1
        work, rundir = onejob.folders(s)
        liquid(s, s.env(), work, rundir)
        minimise(s, work, rundir)
    finally:
        s.stop()
    say("%d gaps: %s" % (len(gaps), "; ".join(gaps)) if gaps else "no gaps")
    return onejob.finish()


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", help="the build tree (default: $ECCE_TEST_BUILD, else build-cmake)")
    ap.add_argument("--keep", action="store_true")
    status = main(ap.parse_args())
    sys.exit(1 if onejob.failures else status)
