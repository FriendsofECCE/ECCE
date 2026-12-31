#!/usr/bin/env python3
"""Psi4 through the real Launch (#1052): an RHF/def2-SVP optimisation of
water and a SAPT0 energy of the water dimer with its two fragments.

Local data, no data server.  Each deck is written by the pack's ai.psi4 (as
the Calculation Editor does), stored with a new calculation and run on
`localhost` through Launch, gensub (psi4_job.py), eccejobmaster,
eccejobstore and eccejobmonitor.  Each must reach "completed" with:

  * water: TE equal to the output's final energy, GEOMTRACE and TEVEC with
    one frame per optimisation step (at least two);
  * the dimer: SAPTELST, SAPTEXCH, SAPTIND, SAPTDISP and SAPTTOT, the parts
    adding up to the total, as the output prints them; no TE.

    tests/launch/psi4_test.py [--build build-cmake] [--keep] [--psi4 PATH]

The Psi4 pack comes from ECCE_PACK_DIRS (the CTest fixture of built packs);
outside CTest the test builds and installs it in its own folder.  Exit
status 77 (CTest SKIP) without Psi4 (ECCE_PSI4, psi4 on PATH or
~/opt/psi4-env/bin/psi4) or the built binaries.
"""

import argparse
import os
import re
import pwd
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tests", "apps"))

import harness  # noqa: E402
from harness import say  # noqa: E402

PACK = os.path.join(REPO, "packs", "Psi4")
WATER = "O 0.0 0.0 0.1173\nH 0.0 0.7572 -0.4692\nH 0.0 -0.7572 -0.4692\n"
# The atoms of the two molecules are mixed on purpose, as in psi4_pack_test.
DIMER = ("O -1.551007 -0.114520 0.0\nO 1.350625 0.111469 0.0\nH -1.934259 0.762503 0.0\n"
         "H -0.599677 0.040712 0.0\nH 1.680398 -0.373741 -0.758561\nH 1.680398 -0.373741 0.758561\n")
SAPT = ("SAPTELST", "SAPTEXCH", "SAPTIND", "SAPTDISP")

failures = []


def check(ok, what):
    say("  %s %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        failures.append(what)
    return ok


def findPsi4(given):
    for path in (given, os.environ.get("ECCE_PSI4"), shutil.which("psi4"),
                 # ctest runs with a scratch HOME, so take the account's own home
                 os.path.join(pwd.getpwuid(os.getuid()).pw_dir, "opt/psi4-env/bin/psi4")):
        if path and os.access(path, os.X_OK):
            return path
    return ""


def packDirs(state):
    """ECCE_PACK_DIRS with the Psi4 pack in it: the fixture's, else our own."""
    have = os.environ.get("ECCE_PACK_DIRS", "")
    if any(os.path.isdir(os.path.join(d, "Psi4")) for d in have.split(os.pathsep) if d):
        return have
    out = os.path.join(state, "packzip")
    dest = os.path.join(state, "packs")
    shutil.rmtree(out, ignore_errors=True)
    shutil.rmtree(dest, ignore_errors=True)
    subprocess.run([sys.executable, os.path.join(REPO, "tools", "packs", "build_pack.py"),
                    os.path.join(PACK, "pack.txt"), out], check=True, stdout=subprocess.DEVNULL)
    env = {k: v for k, v in os.environ.items() if not k.startswith("ECCE_PACK")}
    env.update(ECCE_PACK_DIRS=dest, ECCE_HOME=REPO, ECCE_PACK_NO_NETWORK="1",
               ECCE_REALUSERHOME=os.path.join(state, "packhome"))
    os.makedirs(dest)
    for z in sorted(os.listdir(out)):
        if z.endswith(".zip"):
            subprocess.run([sys.executable, os.path.join(REPO, "scripts", "ecce-pack"), "install",
                            os.path.join(out, z)], env=env, check=True, stdout=subprocess.DEVNULL)
    return dest


def makeDeck(work, name, theory, runtype, atoms, frags="", basis=""):
    """The pack's ai.psi4 writes the input from .param, .frag and .basis."""
    folder = os.path.join(work, name)
    os.makedirs(folder)
    category = {"RHF": "SCF", "SAPT0": "SAPT"}[theory]
    with open(os.path.join(folder, "c.param"), "w") as f:
        f.write("title: %s\nCharge: 0\nCategory: %s\nTheory: %s\nRunType: %s\n"
                "ES.ChemSys.Multiplicity: 1\n" % (name, category, theory, runtype))
    text = "title: %s\nnum_atoms: %d\natom_info: symbol cart\natom_list:\n%s" % (
        name, atoms.count("\n"), atoms)
    if frags:
        ids = sorted(set(frags) - {"0"})
        text += "fragment_states: %d\n%s" % (len(ids), "".join("%s 0 1\n" % i for i in ids))
        text += "atom_fragment_list:\n" + "".join(i + "\n" for i in frags)
    with open(os.path.join(folder, "c.frag"), "w") as f:
        f.write(text)
    with open(os.path.join(folder, "c.basis"), "w") as f:
        f.write(basis)
    deck = os.path.join(folder, "c.psi4in")
    shutil.copy(os.path.join(PACK, "parsers", "psi4.tpl"), deck)
    done = subprocess.run([sys.executable, os.path.join(PACK, "parsers", "ai.psi4"), "-p", "-f", "-b",
                           "-n", "c", "-t", "c.psi4in"], cwd=folder, universal_newlines=True,
                          env=dict(os.environ, PYTHONPATH=os.path.join(REPO, "scripts", "parsers")),
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    check(done.returncode == 0, "%s: ai.psi4 wrote the input" % name) or say(done.stdout)
    xyz = os.path.join(folder, name + ".xyz")
    with open(xyz, "w") as f:
        f.write("%d\n%s\n%s" % (atoms.count("\n"), name, atoms))
    return deck, xyz


def calcDir(url):
    path = url.rstrip("/")
    return path[len("file://"):] if path.startswith("file://") else path


def numbers(calc, key):
    with open(os.path.join(calc, "Props", key), errors="replace") as handle:
        body = handle.read().split(">", 1)[-1]
    return [float(v) for v in re.findall(r"[-+]?\d+\.\d+(?:[eE][-+]?\d+)?", body)]


def run(s, name, deck, xyz, rundir):
    url, out = s.create(name, "psi4_es", deck, "psi4.psi4in", rundir,
                        extra=("procs=1", "code=Psi4", "xyz=" + xyz))
    if not check(url is not None, "%s created" % name):
        say(out)
        return None
    rc, out = s.launch(url)
    say("\n".join("  | " + l for l in out.strip().splitlines()[-6:]))
    if not check(rc == 0, "%s: Launch ran to the end" % name):
        return None
    state = s.waitState(url, seconds=600)
    if not check(state == "completed", "%s reached completed (last: %s)" % (name, state)):
        rc, why = s.driver("reason", url)
        say(why)
        for d, _, files in os.walk(rundir):
            for f in files:
                if f.endswith((".psi4out", ".log", ".err")) or f.startswith("submit"):
                    say("---- %s\n%s" % (os.path.join(d, f), open(os.path.join(d, f), errors="replace").read()[-3000:]))
        return None
    calc = calcDir(url)
    output = os.path.join(calc, "Outputs", "psi4.psi4out")
    check(os.path.exists(output), "%s: the output was stored as Outputs/psi4.psi4out" % name)
    return calc, url


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", help="the build tree (default: $ECCE_TEST_BUILD, else build-cmake)")
    ap.add_argument("--keep", action="store_true")
    ap.add_argument("--psi4", help="the Psi4 program")
    args = ap.parse_args()
    build = harness.buildtree.find(args.build)

    psi4 = findPsi4(args.psi4)
    if not psi4:
        harness.skip("Psi4 is not installed (ECCE_PSI4, psi4 on PATH, ~/opt/psi4-env/bin/psi4)")
    harness.prerequisites(build, ())

    s = harness.Session(build, "psi4", {"Psi4": psi4}, local=True, keep=args.keep)
    os.environ["ECCE_PACK_DIRS"] = packDirs(s.state)
    os.environ["ECCE_PACK_NO_NETWORK"] = "1"
    work = os.path.join(s.state, "decks")
    rundir = os.path.join(s.state, "run")
    shutil.rmtree(work, ignore_errors=True)
    shutil.rmtree(rundir, ignore_errors=True)
    os.makedirs(work)
    os.makedirs(rundir)
    try:
        if not s.services(True):
            check(False, "services came up")
            return 1
        say("== water, RHF/def2-SVP optimisation")
        deck, xyz = makeDeck(work, "water-opt", "RHF", "Geometry", WATER, basis="library def2-svp\n")
        done = run(s, "water-opt", deck, xyz, rundir)
        if done:
            calc, url = done
            props = s.props(url)
            check({"TE", "GEOMTRACE", "TEVEC"} <= set(props), "TE, GEOMTRACE and TEVEC stored (%s)" % props)
            text = open(os.path.join(calc, "Outputs", "psi4.psi4out"), errors="replace").read()
            final = re.findall(r"@\S+ Final Energy:\s+(-?\d+\.\d+)", text)
            if "TE" in props and check(bool(final), "the output has a final optimised energy"):
                te = numbers(calc, "TE")
                check(te and abs(te[-1] - float(final[-1])) < 1e-6,
                      "TE %s is the output's final energy %s" % (te[-1:] or "?", final[-1]))
            if "TEVEC" in props and "GEOMTRACE" in props:
                steps = numbers(calc, "TEVEC")
                coords = numbers(calc, "GEOMTRACE")
                check(len(steps) >= 2, "TEVEC has one energy per step (%d)" % len(steps))
                check(len(coords) == 9 * len(steps),
                      "GEOMTRACE has 3 atoms x 3 coordinates per step (%d numbers)" % len(coords))
                check(steps[-1] <= steps[0], "the energy goes down during the optimisation")

        say("== water dimer, SAPT0 with two fragments")
        deck, xyz = makeDeck(work, "dimer-sapt", "SAPT0", "Energy", DIMER, frags="121122")
        done = run(s, "dimer-sapt", deck, xyz, rundir)
        if done:
            calc, url = done
            props = s.props(url)
            check(set(SAPT + ("SAPTTOT",)) <= set(props), "the SAPT terms are stored (%s)" % props)
            check("TE" not in props, "a SAPT0 run stores no total energy")
            if set(SAPT + ("SAPTTOT",)) <= set(props):
                parts = [numbers(calc, k)[-1] for k in SAPT]
                total = numbers(calc, "SAPTTOT")[-1]
                check(abs(sum(parts) - total) < 1e-3 * max(1.0, abs(total)),
                      "the parts %s add up to the total %s" % (parts, total))
                check(total < 0, "the water dimer is bound (%s)" % total)
    finally:
        left = s.stop()
        if left:
            say("  processes left: %s" % left)
    if failures:
        say("FAILED: %d check(s): %s" % (len(failures), "; ".join(failures)))
        return 1
    say("PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
