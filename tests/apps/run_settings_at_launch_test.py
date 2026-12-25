#!/usr/bin/env python3
"""A GROMACS step launched without its editor ever being opened runs with the
settings its topology asks for (#1507, #1205).

For a Martini membrane, a GROMOS protein and a topology that asks for nothing:
one study whose editors are opened and saved, and one that is only launched,
through the Launch class every way of launching uses.  Their .mdp files must be
the same, byte for byte.  What the user changed, in a field or in the .mdp,
stays.  No GROMACS is needed.

    tests/apps/run_settings_at_launch_test.py --build BUILD
"""
import argparse
import os
import shutil
import sys

import prepare_pack_source_test as pps  # sets the paths of the next two
import harness  # noqa: E402
import gromacs_test

sys.path[:0] = [os.path.join(pps.REPO, "scripts", "parsers"),
                os.path.join(pps.REPO, "packs", "MARTINI", "parsers")]
import gmx_run_lines  # noqa: E402
import martini_source  # noqa: E402

check = gromacs_test.check
STEPS = ("optimize", "equilibrate", "dynamics")
FIXTURES = os.path.join(pps.REPO, "tests", "gromacs_md", "fixtures")


class Mol:
    def __init__(self, name):
        self.name = name


def headers():
    system = {"molecules": [(Mol("POPC"), 128), (Mol("W"), 1200)], "lipids": ["POPC"]}
    return {"martini": martini_source.run_lines(310, False, system),
            "gromos": ["; ECCE-RUN " + line for line in gmx_run_lines.for_prepare("gromos54a7")],
            "plain": []}


def deck(folder):
    path = pps.stored(folder).get("gromacs.mdp")
    if path is None:
        return None
    with open(path, "rb") as f:
        return f.read()


def study(s, name, top, rundir):
    pdb = os.path.join(FIXTURES, "1l2y.pdb")
    rc, out = s.driver("gromacsprepstudy", s.userUrl(), name, pdb, "frag=" + pdb, "unopened", "equilibrate", "dynamics")
    found = [line.strip() for line in out.splitlines() if line.startswith("file://")]
    if not check(rc == 0 and len(found) == 5, "study %s was made" % name):
        raise SystemExit(1)
    urls = dict(zip(STEPS, found[2:]))
    check(all(deck(u.replace("file://", "").rstrip("/")) is None for u in urls.values()),
          "its steps have no .mdp yet, as New leaves them")
    gro = os.path.join(s.state, "start.gro")
    with open(gro, "w") as f:
        f.write("one water\n    3\n" + "".join(
            "    1SOL  %5s%5d%8.3f%8.3f%8.3f\n" % (atom, i, 1 + 0.1 * i, 1, 1)
            for i, atom in enumerate(("OW", "HW1", "HW2"), 1)) + "   3.0   3.0   3.0\n")
    for url in urls.values():
        s.driver("mdsetup", url, "localhost", rundir, s.user())
    ok = s.driver("mdfile", urls["optimize"], top, "topol.gmxtop")[0] == 0 and \
        s.driver("mdfile", urls["optimize"], gro, "start.gro")[0] == 0
    check(ok, "its topology and structure are attached")
    return urls, {k: u.replace("file://", "").rstrip("/") for k, u in urls.items()}


def launch(s, url):
    return s.driver("launch", url)[1]


TAKEN = "taken over from the topology"


def compare(s, w, kind, top, rundir):
    asks = kind != "plain"
    opened, here = study(s, kind + "-opened", top, rundir)
    for step in STEPS:
        ed = w.open(*(("mdoptimize", "MDOptimize") if step == "optimize" else ("mddynamics", "MDDynamics")), opened[step])
        if not asks:
            ed.cmd("pairlist-set 25")       # a change, so that Save writes the file
            ed.cmd("save")
            ed.cmd("pairlist-set 10")
        ed.cmd("save")
        ed.close()

    never, there = study(s, kind + "-never", top, rundir)
    for step in STEPS:
        said = launch(s, never[step])
        if asks:
            check(said.count(TAKEN) == 1, "%s, %s: the launch says so once" % (kind, step))
            check(deck(there[step]) is not None and deck(there[step]) == deck(here[step]),
                  "%s, %s: never opened gives the .mdp of an opened one" % (kind, step))
            has = pps.mdp(there[step])
            check("fourier-nx" not in has, "  and leaves the PME grid to grompp")
            if kind == "gromos":
                want = {"rcoulomb": 1.4, "rvdw": 1.4}
                check(all(float(has.get(k, 0)) == v for k, v in want.items()) and
                      (step == "optimize" or has.get("constraints") == "all-bonds"),
                      "  with the cut-offs and constraints of GROMOS")
            check(TAKEN not in launch(s, never[step]), "  and a second launch has nothing to take over")
        else:
            check(TAKEN not in said and deck(there[step]) is None, "plain, %s: nothing is taken over or written" % step)

    #  An .mdp written before the topology was there.
    early, folders = study(s, kind + "-early", top, rundir)
    for step in STEPS:
        s.driver("mdmdp", early[step], *(["resume"] if step == "dynamics" else []))
        before = deck(folders[step])
        said = launch(s, early[step])
        if asks:
            check(TAKEN in said and deck(folders[step]) == deck(here[step]), "%s, %s: a default .mdp is written again" % (kind, step))
        else:
            check(TAKEN not in said and deck(folders[step]) == before, "plain, %s: the .mdp stays, byte for byte" % step)


def kept(s, w, top, rundir):
    urls, folders = study(s, "kept", top, rundir)
    s.driver("mdmdp", urls["optimize"])
    path = pps.stored(folders["optimize"])["gromacs.mdp"]
    with open(path, "a") as f:
        f.write("emstep = 0.002\n")
    before = deck(folders["optimize"])
    said = launch(s, urls["optimize"])
    check(TAKEN not in said and deck(folders["optimize"]) == before, "an .mdp edited by hand stays")
    check("stays as it is" in said, "and the launch says why")
    ed = w.open("mddynamics", "MDDynamics", urls["equilibrate"])
    ed.cmd("temperature-set 325")
    check(ed.cmd("save") == "ok", "the user changes the temperature")
    ed.close()
    before = deck(folders["equilibrate"])
    said = launch(s, urls["equilibrate"])
    check(TAKEN not in said and deck(folders["equilibrate"]) == before, "the user's settings stay at the launch")
    s.driver("mdmdp", urls["dynamics"], "resume")
    s.driver("setstate", urls["dynamics"], "completed")
    before = deck(folders["dynamics"])
    launch(s, urls["dynamics"])
    check(deck(folders["dynamics"]) == before, "a step that ran stays as it is")


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build")
    ap.add_argument("--keep", action="store_true")
    args = ap.parse_args()
    build = harness.buildtree.find(args.build)
    if not shutil.which("Xvfb"):
        harness.skip("Xvfb is not installed")
    if any(not os.access(os.path.join(build, t), os.X_OK) for t in pps.TOOLS):
        harness.skip("the editors are not built")
    harness.prerequisites(build, ())
    import xdisplay
    true = shutil.which("true")
    s = harness.Session(build, "atlaunch", {"GROMACS": true}, local=True, keep=args.keep)
    try:
        s.registerMachine("localhost", "Shell", {"GROMACS": true})
        if not check(s.services(True), "services came up"):
            return 1
        rundir = os.path.join(s.state, "runs")
        os.makedirs(rundir, exist_ok=True)
        with open(os.path.join(FIXTURES, "topol.top")) as f:
            body = f.read()
        with xdisplay.Display(screen="1366x768x24") as display:
            w = pps.Windows(s, build, display, None)
            for kind, lines in headers().items():
                top = os.path.join(s.state, kind + ".top")
                with open(top, "w") as f:
                    f.write("".join(line + "\n" for line in lines) + body)
                compare(s, w, kind, top, rundir)
                if kind == "martini":
                    kept(s, w, top, rundir)
    finally:
        s.stop()
    print("%d failure(s)" % len(gromacs_test.failures))
    return 1 if gromacs_test.failures else 0


if __name__ == "__main__":
    sys.exit(main())
