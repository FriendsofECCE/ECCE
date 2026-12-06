#!/usr/bin/env python3
"""Regenerate the shipped Docking examples with more poses (#1348).

    tools/examples/redo_docking.py run     --build BUILD --out STAGE
    tools/examples/redo_docking.py install --out STAGE

`run` needs a built tree (BUILD, with an installable ecce-pdbqt), vina on PATH
and no real HOME: it uses the launch-test harness, so every example is made
the way a user makes it -- a calculation, the stored deck and structure, the
real Launch (gensub sub vina, eccejobmaster, eccejobstore, eccejobmonitor).
The deck of each example is its stored Inputs/vina.vinain with only
num_modes and energy_range changed (box, exhaustiveness and seed stay, so the
poses stay reproducible).  The results land in STAGE/<set>/.

`install` copies them into data/client/examples/docking: the .out file, the run
log, Props/POSESCORE and GEOMTRACE, and the run's dates/job id/state in the
stored .ecce-meta; the molecule (Parameters/) stays.  It rewrites stored/stamp
with the same hash StoredCalcCopy::stampOf computes.  Run it on the host that
has the build or copy STAGE back first.

Do NOT run tools/examples/preparse.py on docking, and do not hand-assemble a
stored/ tree: stored/ here is a copy of a launched run (Inputs/, Outputs/,
Props/ and launch_nodes = 1 in .ecce-meta), not a parse of the .out.  A parse
deletes Inputs/ and the launch metadata, and the copy arm of
tests/apps/examples_preparsed_test.py then fails.  preparse.py refuses the set
for that reason (#1393); that refusal is correct.
"""
import argparse
import glob
import os
import re
import shutil
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
DOCKING = os.path.join(REPO, "data", "client", "examples", "docking")
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tests", "launch"))

NUM_MODES, ENERGY_RANGE = "5", "6"
#  Run-dependent keys of the top-level .ecce-meta taken from the new run.
RUN_KEYS = ("completiondate", "creationdate", "startdate", "submitdate",
            "job_jobid", "progress", "state", "createdWith", "currentVersion")


def examples():
    """[(set directory, calculation name)] of the docking examples."""
    found = []
    for out in sorted(glob.glob(os.path.join(DOCKING, "*", "*.out"))):
        found.append((os.path.dirname(out), os.path.basename(out)[:-4]))
    return found


def setDeck(text):
    for key, value in (("num_modes", NUM_MODES), ("energy_range", ENERGY_RANGE)):
        text, n = re.subn(r"^%s\s*=.*$" % key, "%s = %s" % (key, value), text, flags=re.M)
        if n != 1:
            raise SystemExit("deck has no single %s line" % key)
    return text


def xyzOf(frag, name, path):
    atoms = [l.split()[:4] for l in frag.split("atom_list:\n", 1)[1].splitlines() if l.strip()]
    with open(path, "w") as h:
        h.write("%d\n%s\n" % (len(atoms), name))
        for a in atoms:
            h.write("%s %s %s %s\n" % tuple(a))


def run(build, out):
    import harness
    vina = shutil.which("vina")
    pdbqt = os.environ.get("ECCE_PDBQT") or os.path.join(build, "ecce-pdbqt")
    if not vina or not os.access(pdbqt, os.X_OK):
        raise SystemExit("needs vina on PATH and ecce-pdbqt in " + build)
    os.environ["ECCE_PDBQT"] = pdbqt
    os.environ.setdefault("ECCE_DOCKSPLIT", os.path.join(build, "ecce-docksplit"))
    harness.prerequisites(build, ())
    s = harness.Session(build, "vina-redo", {"Vina": vina}, local=True)
    work = os.path.join(s.state, "decks")
    rundir = os.path.join(s.state, "run")
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    os.makedirs(rundir, exist_ok=True)
    try:
        if not s.services(True):
            raise SystemExit("services did not come up")
        for setDir, name in examples():
            stored = os.path.join(setDir, "stored", name)
            deck = os.path.join(work, name + ".vinain")
            with open(os.path.join(stored, "Inputs", "vina.vinain")) as h:
                open(deck, "w").write(setDeck(h.read()))
            structure = os.path.join(work, "vina.vinafrag")
            shutil.copy(os.path.join(stored, "Inputs", "vina.vinafrag"), structure)
            xyz = os.path.join(work, name + ".xyz")
            xyzOf(open(structure).read(), name, xyz)
            url, text = s.create(name, "vina_es", deck, "vina.vinain", rundir,
                                 extra=("procs=4", "code=Vina", "xyz=" + xyz,
                                        "input=" + structure))
            if url is None:
                raise SystemExit(text)
            harness.say("--- " + name)
            rc, text = s.launch(url)
            state = s.waitState(url, seconds=3600)
            if rc != 0 or state != "completed":
                raise SystemExit("%s: launch rc %d, state %s\n%s" % (
                    name, rc, state, s.driver("reason", url)[1]))
            time.sleep(2)
            calc = url.rstrip("/")
            calc = calc[len("file://"):] if calc.startswith("file://") else calc
            dst = os.path.join(out, os.path.basename(setDir))
            shutil.rmtree(dst, ignore_errors=True)
            shutil.copytree(calc, dst, symlinks=True)
            open(os.path.join(dst, "ECCE_HOME"), "w").write(s.home)
            harness.say("staged " + dst)
    finally:
        s.stop()


def readMeta(path):
    return [l.rstrip("\n").split("\t") for l in open(path, errors="replace")]


def install(out):
    import preparse
    for setDir, name in examples():
        src = os.path.join(out, os.path.basename(setDir))
        stored = os.path.join(setDir, "stored", name)
        outs = os.path.join(src, "Outputs", "vina.vinaout")
        if not os.path.exists(outs):
            raise SystemExit("no run staged for " + name)
        home = open(os.path.join(src, "ECCE_HOME")).read().strip()
        for sub in ("Outputs/vina.vinaout", "Outputs/eccejobstorelog.ecce_run_log",
                    "Props/POSESCORE", "Props/GEOMTRACE"):
            shutil.copy(os.path.join(src, sub), os.path.join(stored, sub))
        shutil.copy(outs, os.path.join(setDir, name + ".out"))
        new = {f[1].rsplit(":", 1)[-1]: f
               for f in readMeta(os.path.join(src, ".ecce-meta")) if len(f) >= 3}
        lines = []
        for f in readMeta(os.path.join(stored, ".ecce-meta")):
            key = f[1].rsplit(":", 1)[-1] if len(f) >= 3 else ""
            if key in RUN_KEYS and key in new:
                f = new[key]
            lines.append("\t".join(f))
        with open(os.path.join(stored, ".ecce-meta"), "w") as h:
            h.write("\n".join(lines) + "\n")
        for base, _d, names in os.walk(stored):
            for n in names:
                if n == ".ecce-meta" or n.endswith(".ecce_run_log"):
                    p = os.path.join(base, n)
                    t = open(p, errors="surrogateescape").read()
                    for prefix in (home, os.path.dirname(home)):
                        t = t.replace(prefix, "<ecce>")
                    open(p, "w", errors="surrogateescape").write(t)
        preparse.neutralPaths(stored)
        with open(os.path.join(setDir, "stored", "stamp"), "w") as h:
            h.write(preparse.stamp(os.path.join(setDir, name + ".out")) + "\n")
        n = open(os.path.join(setDir, name + ".out"), errors="replace").read()
        print("%s: %d poses, ECCE-VINA-CONFIG %d" % (
            name, n.count("ECCE-DOCK-FRAME"), n.count("ECCE-VINA-CONFIG")))


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("mode", choices=("run", "install"))
    ap.add_argument("--build", default=os.path.join(REPO, "build-cmake"))
    ap.add_argument("--out", required=True)
    args = ap.parse_args()
    if args.mode == "run":
        run(os.path.abspath(args.build), os.path.abspath(args.out))
    else:
        install(os.path.abspath(args.out))


if __name__ == "__main__":
    main()
