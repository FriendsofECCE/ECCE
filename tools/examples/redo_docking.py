#!/usr/bin/env python3
"""Regenerate the shipped Docking examples with more poses (#1348).

    tools/examples/redo_docking.py run       --build BUILD --out STAGE
    tools/examples/redo_docking.py install   --out STAGE
    tools/examples/redo_docking.py structure --build BUILD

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
with the same hash StoredCalcCopy::stampOf computes, and takes the run host out
of what it copies (paths, the client name, the ecce-pdbqt it was given).  Run it
on the host that has the build or copy STAGE back first.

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
#  The complex each example was built from.  `structure` reads these through
#  the PDB path, so the stored molecule keeps its residues: without them the
#  Poses panel can name no contacting residue at all (#1414).
FIXTURES = {"ache_huprine": "1e66-complex.pdb",
            "hiv_protease_xk263": "1hvr-complex.pdb",
            "mpro_nirmatrelvir": "7rfw-complex.pdb"}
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


def atomsOf(mvm):
    """[(symbol, x, y, z)] of an MVM's atom_list, rounded to the written digits."""
    out = []
    for line in mvm.split("atom_list: \n", 1)[1].splitlines():
        f = line.split()
        if len(f) != 4:
            break
        out.append((f[0], round(float(f[1]), 3), round(float(f[2]), 3),
                    round(float(f[3]), 3)))
    return out


def everyConformer(src, dst):
    """A copy of the PDB with the altLoc column blank, written to dst.

    The stored molecules hold every alternate location (1E66 keeps both of its
    115-atom pairs), while the PDB reader keeps the blank one alone.  The poses
    are indexed by atom order, so the molecule has to come back atom for atom;
    blanking column 17 asks for exactly that and changes nothing for a file
    without alternates.
    """
    with open(dst, "w") as h:
        for l in open(src, errors="surrogateescape"):
            if l.startswith(("ATOM  ", "HETATM")) and len(l) > 16:
                l = l[:16] + " " + l[17:]
            h.write(l)
    return dst


def structure(build):
    """Rewrite each example's stored molecule from its PDB, residues and all.

    The poses are indexed by atom order, so the new molecule must be the old
    one atom for atom: this refuses to install anything else.  The stamp covers
    the .out alone, so it does not change.
    """
    import harness
    harness.prerequisites(build, ())
    s = harness.Session(build, "vina-structure", {}, local=True)
    work = os.path.join(s.state, "decks")
    os.makedirs(work, exist_ok=True)
    try:
        if not s.services(True):
            raise SystemExit("services did not come up")
        for setDir, name in examples():
            fixture = everyConformer(
                os.path.join(REPO, "tests", "dock", "fixtures", FIXTURES[name]),
                os.path.join(work, FIXTURES[name]))
            stored = os.path.join(setDir, "stored", name)
            old = os.path.join(stored, "Parameters", "chemsys.mvm")
            deck = os.path.join(work, name + ".vinain")
            shutil.copy(os.path.join(stored, "Inputs", "vina.vinain"), deck)
            url, text = s.create(name, "vina_es", deck, "vina.vinain", work,
                                 extra=("code=Vina", "pdb=" + fixture))
            if url is None:
                raise SystemExit(text)
            calc = url[len("file://"):] if url.startswith("file://") else url
            new = os.path.join(calc.rstrip("/"), "Parameters", "chemsys.mvm")
            a, b = atomsOf(open(old).read()), atomsOf(open(new).read())
            if a != b:
                raise SystemExit("%s: %s does not match the stored molecule "
                                 "(%d atoms against %d)" % (name, FIXTURES[name],
                                                            len(b), len(a)))
            text = open(new).read()
            if "pdb_list" not in text:
                raise SystemExit("%s: the new molecule has no residues" % name)
            shutil.copy(new, old)
            print("%s: %d atoms, residues from %s" % (name, len(b), FIXTURES[name]))
    finally:
        s.stop()


def neutralRun(stored, home):
    """Take this run's host out of the sidecars and the run log.

    preparse's own patterns only know /tmp and ~/.cache, so a run under some
    other session root keeps its paths, and replacing the home prefix on its
    own leaves halves like "<ecce><rundir>".  The calculation and the job
    cache sit beside ECCE_HOME, not under it: map them whole, from the session
    root, before the home prefix, and let preparse mop up the rest.
    """
    root = os.path.dirname(home)
    rules = ((re.compile(re.escape(root) + r"/(localdata|tmp/ecce_)[^\s\"\'<>&]*"),
              "<rundir>"),
             (re.compile(re.escape(home)), "<ecce>"),
             (re.compile(re.escape(root)), "<ecce>"))
    for base, _dirs, names in os.walk(stored):
        for n in names:
            if n != ".ecce-meta" and not n.endswith(".ecce_run_log"):
                continue
            path = os.path.join(base, n)
            text = open(path, errors="surrogateescape").read()
            for rx, to in rules:
                if n != ".ecce-meta":
                    to = to.replace("<", "&lt;").replace(">", "&gt;")
                text = rx.sub(to, text)
            if n != ".ecce-meta":
                text = re.sub(r'(name="eccejobstore running on client"[^>]*>)\S+',
                              r"\1localhost", text)
            open(path, "w", errors="surrogateescape").write(text)


def neutralOutput(path):
    """The .out keeps the ecce-pdbqt it was handed; for the run that makes the
    examples that is a build tree, and only the installed path means anything
    to a reader."""
    text = open(path, errors="surrogateescape").read()
    text = re.sub(r"(ecce-pdbqt path: )\S+", r"\1<ecce>/bin/ecce-pdbqt", text)
    open(path, "w", errors="surrogateescape").write(text)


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
        # results.h5 holds the same poses again: leaving it behind makes the
        # stored copy disagree with its own .out, which the examples test sees.
        for sub in ("Outputs/vina.vinaout", "Outputs/eccejobstorelog.ecce_run_log",
                    "Outputs/results.h5",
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
        neutralRun(stored, home)
        preparse.neutralPaths(stored)
        neutralOutput(os.path.join(setDir, name + ".out"))
        neutralOutput(os.path.join(stored, "Outputs", "vina.vinaout"))
        with open(os.path.join(setDir, "stored", "stamp"), "w") as h:
            h.write(preparse.stamp(os.path.join(setDir, name + ".out")) + "\n")
        n = open(os.path.join(setDir, name + ".out"), errors="replace").read()
        print("%s: %d poses, ECCE-VINA-CONFIG %d" % (
            name, n.count("ECCE-DOCK-FRAME"), n.count("ECCE-VINA-CONFIG")))


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("mode", choices=("run", "install", "structure"))
    ap.add_argument("--build", default=os.path.join(REPO, "build-cmake"))
    ap.add_argument("--out")
    args = ap.parse_args()
    if args.mode == "structure":
        structure(os.path.abspath(args.build))
        return
    if not args.out:
        raise SystemExit("--out is required for " + args.mode)
    if args.mode == "run":
        run(os.path.abspath(args.build), os.path.abspath(args.out))
    else:
        install(os.path.abspath(args.out))


if __name__ == "__main__":
    main()
