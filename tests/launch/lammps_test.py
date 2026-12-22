#!/usr/bin/env python3
"""LAMMPS from its code pack through the real Launch (#1171), local data.

An argon crystal: a short NVT run on two processes, then a minimisation, each
created, launched and followed to "completed", with the release, the energies,
the trajectory, results.h5 and the last Progress snapshot stored. The pack is the one the build made (ECCE_PACK_DIRS, set by CTest).
Then the same calculation without the pack: Launch stops at its first step and
names the pack.

    tests/launch/lammps_test.py [--build build-cmake] [--keep]

Exit status 77 (CTest SKIP) without lmp, mpirun, the pack or the built binaries.
"""
import argparse
import os
import re
import shutil
import subprocess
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
                        extra=("procs=%d" % procs, "code=LAMMPS", "xyz=" + xyz, "theory=FF:" + settings.get("theory", "LJ"),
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


def results(s, build, url, name, frames, dynamics):
    """The properties, results.h5 and the last Progress snapshot."""
    calc = calcDir(url)
    props = s.props("file://" + calc)
    say("  properties: " + " ".join(props))
    want = ["TE", "TEVEC", "MDPEVEC", "PRESSVEC", "GEOMTRACE", "LATTICEVEC", "ETIME"]
    want += ["MDKEVEC", "TEMPVEC", "TIMEVEC", "MDVOLVEC", "MDDENSVEC"] if dynamics else ["FMAX"]
    missing = [k for k in want if k not in props]
    check(not missing, "%s: the properties are stored, missing: %s" % (name, missing))
    if "GEOMTRACE" in props:
        text = open(os.path.join(calc, "Props", "GEOMTRACE"), errors="replace").read()
        check(len(re.findall(r"<step ", text)) == frames, "%s: %d frames in the trace" % (name, frames))
    tool = os.path.join(build, "ecce-results")
    h5 = os.path.join(calc, "Outputs", "results.h5")
    if check(os.path.exists(h5), "%s: results.h5 is stored" % name) and os.access(tool, os.X_OK):
        out = subprocess.run([tool, "show", h5], env=s.env(), stdout=subprocess.PIPE, universal_newlines=True).stdout
        trace = "trace %s: %d points, energy, cell%s" % (("md", frames, ", time") if dynamics else
                                                         ("optimization", frames, ""))
        check(trace in out, "%s: results.h5 has '%s'" % (name, trace) + ("" if trace in out else ": " + out))
    rc, stored = s.driver("progress", url)
    check(rc == 0 and re.search(r"md point=400/400" if dynamics else r"cg point=\d+/5000", stored) and
          "done=yes" in stored, "%s: the stored progress: %r" % (name, stored[-200:]))


def inBuilder(s, build, url, shots):
    """The finished melt opened in the Builder: its beads, and its trace played."""
    import builder_edit_bugs_test as eb
    import builder_overlay_test as bo
    import xdisplay
    if not shutil.which("Xvfb") or not os.access(os.path.join(build, "builder"), os.X_OK):
        say("  note  no Xvfb or no builder: the melt is not opened")
        return
    for exe in bo.GUI:
        harness.link(os.path.join(build, exe), os.path.join(s.home, "bin", exe))
    wrappers = os.path.join(s.state, "wrappers")
    shutil.rmtree(wrappers, ignore_errors=True)
    shutil.copytree(os.path.join(build, "wrappers"), wrappers)
    for entry in os.listdir(wrappers):
        os.chmod(os.path.join(wrappers, entry), 0o755)
    xdisplay.SCREEN = "1366x768x24"
    with xdisplay.Display() as display:
        env = s.env({"DISPLAY": display.name, "GTK_THEME": "Adwaita", "PATH": wrappers + os.pathsep + s.env()["PATH"]})
        os.makedirs(shots, exist_ok=True)
        image = os.path.join(shots, "melt-run.png")
        log = eb.runBuilder(s, env, wrappers, "melt", ["wait 3000", "context " + url, "wait 6000", "info", "plist",
                            "property Geometry Trace", "wait 3000", "info", "style CPK", "viewall", "wait 1000",
                            "saveimage %s 1" % image, "shot panel", "quit"], shots, structure=None)
        counts = re.findall(r"BUILDER: atoms=(\d+) lattice=(\w+)", log)
        check(counts and set(counts) == {("400", "yes")}, "melt: 400 beads and the cell in the Builder: %s" % counts)
        check("Geometry Trace" in log and "BUILDER: entry" in log, "melt: Geometry Trace is offered")
        check(os.path.exists(image) and "holds" not in log, "melt: the frames fit the structure")
        if not counts:
            say("\n".join("  | " + l for l in log.splitlines()[-30:]))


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
    ap.add_argument("--shots", help="folder for the pictures of the melt")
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
            results(s, build, url, "nvt", 5, True)
        say("--- the same crystal, minimised with its cell")
        first = url
        url = create(s, "min", atoms, cell, "Geometry", work, rundir, 1, LJParameters=systems.ARGON, Cutoff=7.0,
                     RelaxCell=1, ThermoEvery=5, FrameEvery=5)
        log = url and runJob(s, url, "min")
        if log:
            rows = systems.thermo(log)
            check(rows[-1]["PotEng"] < rows[0]["PotEng"], "min: the energy went down")
            results(s, build, url, "min", len(rows), False)
        say("--- the help page's example, kaolinite with ClayFF, 0.1 ps of it")
        atoms, cell = systems.repeat(*systems.readPdb(os.path.join(
            REPO, "third_party/minff/unit_cells/Kaolinite_GII_0.0487.pdb")), n=(4, 2, 3))
        url = create(s, "kaolinite", atoms, cell, "Molecular Dynamics", work, rundir, 2, theory="ClayFF",
                     Ensemble="NPT", CellShape="triclinic", Temperature=300, TimeStep=0.5, Steps=200,
                     ThermoEvery=40, FrameEvery=40, PressDamp=500)
        log = url and runJob(s, url, "kaolinite")
        if log:
            volume = [row["Volume"] for row in systems.thermo(log)]
            check(len(volume) == 6 and abs(volume[-1] / volume[0] - 1) < 0.05, "kaolinite: the crystal holds, %.0f A^3" % volume[-1])
        say("--- bead-spring melt, reduced units")
        url = create(s, "melt", [("C", [0.0, 0.0, 0.0])], None, "Molecular Dynamics", work, rundir, 2,
                     theory="KremerGrest", Chains=20, ChainLength=20, Steps=1000)
        log = url and runJob(s, url, "melt")
        if log:
            props = s.props("file://" + calcDir(url))
            with open(os.path.join(calcDir(url), "Parameters", "chemsys.mvm")) as h:
                stored = h.read()
            check("length_unit: sigma" in stored and "num_atoms: 400\n" in stored and
                  "num_bonds: 380\n" in stored and "bead_list:" in stored,
                  "melt: the calculation holds the chains it ran")
            trace = open(os.path.join(calcDir(url), "Props", "BEADTRACE")).read() if "BEADTRACE" in props else ""
            check(len(re.findall(r"<step ", trace)) == 11 and 'units="sigma"' in trace, "melt: 11 frames in sigma: "
                  + trace[:300])
            check({"LJTEVEC", "LJTEMPVEC", "LJPRESSVEC"} <= set(props) and
                  not {"TE", "TEVEC", "TEMPVEC", "PRESSVEC", "GEOMTRACE"} & set(props),
                  "melt: reduced values only: " + " ".join(props))
            inBuilder(s, build, url, args.shots or os.path.join(s.state, "shots"))
        say("--- the pack removed")
        if first:
            atoms, cell = systems.fcc(["Ar"], 5.3, 3)
            url = create(s, "nopack", atoms, cell, "Geometry", work, rundir, 1, LJParameters=systems.ARGON)
            if url:
                withoutPack(s, build, url)
    finally:
        s.stop()
    say("%d failed: %s" % (len(failures), "; ".join(failures)) if failures else "all passed")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
