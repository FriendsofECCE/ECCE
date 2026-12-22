#!/usr/bin/env python3
"""LAMMPS from its code pack through the real Launch (#1171), local data.

An argon crystal: a short NVT run on two processes, then a minimisation, each
created, launched and followed to "completed", with the release stored and the
output kept. The pack is the one the build made (ECCE_PACK_DIRS, set by CTest).
Then the same calculation without the pack: Launch stops at its first step and
names the pack.

    tests/launch/lammps_test.py [--build build-cmake] [--keep]

Exit status 77 (CTest SKIP) without lmp, mpirun, the pack or the built binaries.
"""
import argparse
import os
import re
import shutil
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tests", "apps"))
sys.path.insert(0, os.path.join(REPO, "tests", "lammps"))

import harness  # noqa: E402
from harness import say  # noqa: E402
import systems  # noqa: E402

failures = []


def check(ok, what):
    say("  %s %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        failures.append(what)
    return ok


def calcDir(url):
    path = url.rstrip("/")
    return path[len("file://"):] if path.startswith("file://") else path


def create(s, name, atoms, cell, runtype, work, rundir, procs, **settings):
    text, err = systems.deck(os.path.join(work, name), atoms, cell, runtype, **settings)
    if not check(text is not None, "%s: ai.lammps wrote the deck" % name):
        say(err)
        return None
    path = os.path.join(work, name + ".lmpin")
    open(path, "w").write(text)
    xyz = os.path.join(work, name + ".xyz")
    with open(xyz, "w") as h:
        h.write("%d\n%s\n" % (len(atoms), name))
        for a, r in atoms:
            h.write("%s %.6f %.6f %.6f\n" % ((a,) + tuple(r)))
    url, out = s.create(name, "lammps_es", path, "lammps.lmpin", rundir,
                        extra=("procs=%d" % procs, "code=LAMMPS", "xyz=" + xyz, "theory=FF:LJ",
                               "runtype=" + runtype))
    if not check(url is not None, "%s created" % name):
        say(out)
    return url


def runJob(s, url, name):
    rc, out = s.launch(url)
    say("\n".join("  | " + l for l in out.strip().splitlines()[-6:]))
    if not check(rc == 0, "%s: Launch ran to the end" % name):
        return None
    state = s.waitState(url, seconds=300)
    if not check(state == "completed", "%s reached completed (last: %s)" % (name, state)):
        say(s.driver("reason", url)[1])
        return None
    time.sleep(2)
    path = os.path.join(calcDir(url), "Outputs", "lammps.lmpout")
    if not check(os.path.exists(path), "%s: the output was stored" % name):
        return None
    log = open(path, errors="replace").read()
    with open(os.path.join(calcDir(url), ".ecce-meta"), errors="replace") as h:
        version = [l for l in h if "ecce:version" in l]
    release = re.search(r"LAMMPS \((.+)\)", log)
    check(release and version and release.group(1) in version[0],
          "%s: the LAMMPS release is stored: %r" % (name, version[:1]))
    return log


def withoutPack(s, build, url):
    """Launch with no pack folder and the stand-ins an install carries."""
    made = os.path.join(build, "packs", "missing-packs")
    if not check(os.path.exists(os.path.join(made, "LAMMPS.edml")), "the build made the LAMMPS stand-in"):
        return
    data, real = os.path.join(s.state, "nopack-data"), os.path.join(s.home, "data")
    shutil.rmtree(data, ignore_errors=True)
    for sub, own in (("", ("client",)), ("client", ("config", "cap")),
                     ("client/config", ("missing-packs",)), ("client/cap", ("LAMMPS.edml",))):
        os.makedirs(os.path.join(data, sub), exist_ok=True)
        for n in os.listdir(os.path.join(real, sub)):
            if n not in own:
                os.symlink(os.path.join(real, sub, n), os.path.join(data, sub, n))
    shutil.copytree(made, os.path.join(data, "client/config/missing-packs"))
    empty = os.path.join(s.state, "nopacks")
    os.makedirs(empty, exist_ok=True)
    rc, out = s.driver("launch", url, extra={"ECCE_DATA": data, "ECCE_PACK_DIRS": empty})
    check(rc != 0 and "LAMMPS code pack" in out, "without the pack Launch stops and names it: %s"
          % out.strip().splitlines()[-1:])


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", help="the build tree (default: $ECCE_TEST_BUILD, else build-cmake)")
    ap.add_argument("--keep", action="store_true")
    args = ap.parse_args()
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

    s = harness.Session(build, "lammps", {"LAMMPS": lmp}, local=True, keep=args.keep)
    work = os.path.join(s.state, "decks")
    rundir = os.path.join(s.state, "run")
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    os.makedirs(rundir, exist_ok=True)
    try:
        if not s.services(True):
            check(False, "services came up")
            return 1
        atoms, cell = systems.fcc(["Ar"], 5.3, 3)
        say("--- argon crystal, NVT, two processes")
        url = create(s, "nvt", atoms, cell, "Molecular Dynamics", work, rundir, 2,
                     LJParameters=systems.ARGON, Cutoff=7.0, Ensemble="NVT", Temperature=60, Steps=400, ThermoEvery=100)
        log = url and runJob(s, url, "nvt")
        if log:
            check(len(systems.thermo(log)) == 5 and "on 2 procs" in log, "nvt: five energy lines, two processes")
        say("--- the same crystal, minimised with its cell")
        first = url
        url = create(s, "min", atoms, cell, "Geometry", work, rundir, 1, LJParameters=systems.ARGON, Cutoff=7.0,
                     RelaxCell=1)
        log = url and runJob(s, url, "min")
        if log:
            rows = systems.thermo(log)
            check(rows[-1]["PotEng"] < rows[0]["PotEng"], "min: the energy went down")
        say("--- the pack removed")
        if first:
            url = create(s, "nopack", atoms, cell, "Geometry", work, rundir, 1, LJParameters=systems.ARGON)
            if url:
                withoutPack(s, build, url)
    finally:
        s.stop()
    say("%d failed: %s" % (len(failures), "; ".join(failures)) if failures else "all passed")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
