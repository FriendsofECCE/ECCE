#!/usr/bin/env python3
"""The job store keeps the frames of a running job and puts the final ones in
their place (#752), with fake_md.py as the LAMMPS of the real pack, local data.

  a. a run too short for live frames: its stored steps are the reference
  b. a run that waits: the frames so far are stored while it runs, and in the
     end every file of steps is byte for byte that of a
  c. terminated half way: the live frames stay
  d. the same calculation again: it starts empty and ends as a

    tests/launch/live_store_test.py [--build build-cmake] [--keep]

Exit status 77 (CTest SKIP) without the pack or the built binaries.
"""
import argparse
import os
import re
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import onejob  # noqa: E402
from onejob import REPO, check, harness, say, stored  # noqa: E402

sys.path.insert(0, os.path.join(REPO, "tests", "lammps"))
import systems  # noqa: E402

STEPS = ("GEOMTRACE", "LATTICEVEC", "FRAMETIME")
FRAMES, MD = 12, "Molecular Dynamics"


def steps(text):
    return re.findall(r"<step .*?</step>", text, re.S)


def kept(url):
    return {key: stored(url, key) for key in STEPS}


class Runs:
    def __init__(self, s):
        self.s = s
        self.work, self.rundir = onejob.folders(s)

    def control(self, name, stop):
        """What the next job reads: the frame it waits after, or none."""
        folder = os.path.join(self.s.state, "control-" + name)
        os.makedirs(folder)
        with open(os.path.join(folder, "stops"), "w") as h:
            h.write("%d" % stop if stop else "")
        with open(os.path.join(self.s.state, "control"), "w") as h:
            h.write(folder)
        return lambda: open(os.path.join(folder, "go.%d" % stop), "w").close()

    def create(self, name):
        atoms, cell = systems.fcc(["Ar"], 10.0, 2)
        text, err = systems.deck(os.path.join(self.work, name), atoms, cell, MD, LJParameters="Ar 0.238 3.405",
                                 Cutoff=7.0, Ensemble="NVE", Temperature=60, Steps=100 * (FRAMES - 1), FrameEvery=100)
        if text is None:
            sys.exit(err)
        path, xyz = os.path.join(self.work, name + ".lmpin"), os.path.join(self.work, name + ".xyz")
        with open(path, "w") as h:
            h.write(text)
        with open(xyz, "w") as h:
            h.write("%d\n%s\n" % (len(atoms), name) + "".join("%s %.6f %.6f %.6f\n" % ((a,) + tuple(r)) for a, r in atoms))
        url, out = self.s.create(name, "lammps_es", path, "lammps.lmpin", self.rundir,
                                 extra=("procs=1", "code=LAMMPS", "xyz=" + xyz, "theory=FF:LJ", "runtype=" + MD))
        check(url is not None, name + ": created", out)
        return url

    def launch(self, url, what):
        rc, out = self.s.launch(url)
        return check(rc == 0, what + ": Launch ran to the end", out[-1500:])

    def live(self, url, what, count):
        """The stored steps once COUNT are there, with the job still running."""
        end = time.time() + 150
        while time.time() < end and len(steps(stored(url, "GEOMTRACE"))) < count:
            time.sleep(0.5)
        time.sleep(3)
        now = kept(url)
        check([len(steps(now[key])) for key in STEPS] == [count] * 3, "%s: %d frames are stored" % (what, count),
              [len(steps(now[key])) for key in STEPS])
        state = self.s.state_of(url)
        check(state == "running", what + ": while the job runs", state)
        return now

    def finished(self, url, what):
        state = self.s.waitState(url, seconds=240)
        if not check(state == "completed", "%s: completed (last: %s)" % (what, state)):
            say(self.s.driver("reason", url)[1])
        time.sleep(2)
        return kept(url)


def main(args):
    build = harness.buildtree.find(args.build)
    dirs = [d for d in os.environ.get("ECCE_PACK_DIRS", "").split(os.pathsep) if d]
    if not any(os.path.isdir(os.path.join(d, "LAMMPS")) for d in dirs):
        harness.skip("the LAMMPS pack is not installed in ECCE_PACK_DIRS")
    harness.prerequisites(build, ())
    os.environ["ECCE_LIVE_SECONDS"] = "1"
    s = harness.Session(build, "live-store", {}, local=True, keep=args.keep)
    program = os.path.join(s.state, "lmp")
    with open(program, "w") as h:
        h.write('#!/bin/sh\nexec "%s" "%s" "$(cat "%s")" lmp "$@"\n' % (
            sys.executable, os.path.join(REPO, "tests", "parsers", "fake_md.py"), os.path.join(s.state, "control")))
    os.chmod(program, 0o755)
    with open(os.path.join(s.state, ".ECCE", "CONFIG.localhost"), "w") as h:
        h.write("LAMMPS: %s\n" % program)
    try:
        if not check(s.services(True), "services came up"):
            return 1
        runs = Runs(s)

        say("--- a. no live frames")
        runs.control("a", None)
        url = runs.create("plain")
        if not url or not runs.launch(url, "a"):
            return 1
        plain = runs.finished(url, "a")
        whole = {key: steps(plain[key]) for key in STEPS}
        if not check([len(whole[key]) for key in STEPS] == [FRAMES] * 3, "a: %d frames are stored" % FRAMES,
                     [len(whole[key]) for key in STEPS]):
            return 1

        def first(now, count, what):
            check(all(steps(now[key]) == whole[key][:count] for key in STEPS), what + ": they are the first of a")

        def ends(now, what):
            differ = [key for key in STEPS if now[key] != plain[key]]
            check(not differ, what + ": the stored steps are byte for byte those of a", differ)

        say("--- b. live frames, then the final trajectory")
        go = runs.control("b", 7)
        url = runs.create("live")
        if url and runs.launch(url, "b"):
            first(runs.live(url, "b", 7), 7, "b")
            go()
            ends(runs.finished(url, "b"), "b")

        say("--- c. terminated half way")
        runs.control("c", 5)
        url = runs.create("stopped")
        if url and runs.launch(url, "c"):
            before = runs.live(url, "c", 5)
            rc, out = s.driver("kill", url)
            check(rc == 0, "c: terminate was asked for", out)
            state = s.waitState(url, seconds=240)
            check(state == "killed", "c: the state is killed (last: %s)" % state)
            time.sleep(3)
            check(kept(url) == before, "c: the live frames are still there", {k: len(steps(v)) for k, v in kept(url).items()})

            say("--- d. the same calculation again")
            go = runs.control("d", 3)
            rc, out = s.driver("rerun", url)
            check(rc == 0, "d: reset for a rerun", out)
            if runs.launch(url, "d"):
                first(runs.live(url, "d", 3), 3, "d")
                go()
                ends(runs.finished(url, "d"), "d")
    finally:
        s.stop()
    return onejob.finish()


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", help="the build tree (default: $ECCE_TEST_BUILD, else build-cmake)")
    ap.add_argument("--keep", action="store_true")
    sys.exit(main(ap.parse_args()))
