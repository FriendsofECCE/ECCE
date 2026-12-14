#!/usr/bin/env python3
"""A Docking set-up calculation is drawn with its bonds (#1419).

New > Docking (Vina) on 1iep.pdb, answered Yes to the protein-and-ligand
split, then Create.  The calculation that reaches the Builder must draw the
bonds its stored structure holds -- the ligand as a bonded molecule, not as
loose balls.  The shipped Vina examples do not cover this: their structure
comes from the job driver, which reads the whole PDB with bond perception,
while Docking set-up stores the receptor without bonds on purpose.

    tests/apps/dock_setup_bonds_test.py [--build build-cmake] [--keep]

Exit status 77 (skip) without Xvfb or the build.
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
sys.path.insert(0, os.path.join(REPO, "tests", "launch"))

import builder_overlay_test as bo   # noqa: E402
import harness                      # noqa: E402
import addh_styles                  # noqa: E402
from harness import say             # noqa: E402

PDB = os.path.join(REPO, "tests", "dock", "fixtures", "1iep.pdb")
META = os.path.join(REPO, "tools", "screenshots", "data", "project.ecce-meta")

failures = []


def storedBytes(folder):
    """How much the data server holds under `folder` -- the structure is by
    far the largest part of it, and it arrives after Create has answered."""
    total = 0
    for dirpath, _dirs, names in os.walk(folder):
        for name in names:
            try:
                total += os.path.getsize(os.path.join(dirpath, name))
            except OSError:
                pass
    return total


def check(ok, what, detail=""):
    say("  %s %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        failures.append(what)
        if detail:
            say("      | " + detail[-500:])
    return ok


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", default=os.environ.get(
        "ECCE_TEST_BUILD", os.path.join(REPO, "build-cmake")))
    ap.add_argument("--keep", action="store_true")
    args = ap.parse_args()
    build = os.path.abspath(args.build)
    if not shutil.which("Xvfb"):
        harness.skip("Xvfb is not installed")
    if not os.path.exists(PDB):
        harness.skip("the PDB fixture %s is not here" % PDB)
    harness.prerequisites(build, ())
    for exe in ("builder", "organizer"):
        if not os.access(os.path.join(build, exe), os.X_OK):
            harness.skip("%s is not built in %s" % (exe, build))
    import xdisplay

    s = harness.Session(build, "dockbonds", {}, local=True, keep=args.keep)
    for exe in ("builder", "organizer"):
        harness.link(os.path.join(build, exe), os.path.join(s.home, "bin", exe))
    gw = os.path.join(REPO, "packaging", "gateway")
    for entry in os.listdir(gw):
        if entry.startswith("ecce-"):
            harness.link(os.path.join(gw, entry), os.path.join(s.home, "bin", entry))
    wrappers = os.path.join(s.state, "wrappers")
    shutil.rmtree(wrappers, ignore_errors=True)
    shutil.copytree(os.path.join(build, "wrappers"), wrappers)
    for entry in os.listdir(wrappers):
        os.chmod(os.path.join(wrappers, entry), 0o755)

    project = os.path.join(s.localData(), "users", "local", "p")
    os.makedirs(project, exist_ok=True)
    shutil.copy(META, os.path.join(project, ".ecce-meta"))

    display = None
    try:
        if not s.services(True):
            check(False, "services came up")
            return 1
        display = xdisplay.Display().__enter__()
        png = os.path.join(s.state, "png")
        os.makedirs(png, exist_ok=True)
        env = s.env({"DISPLAY": display.name, "GTK_THEME": "Adwaita",
                     "ECCE_TEST_ORGANIZER_NOLAUNCH": "1",
                     "PATH": wrappers + os.pathsep + s.env()["PATH"]})

        cmds = os.path.join(s.state, "organizer.cmd")
        open(cmds, "w").write("docksetup show file://%s\n" % project)
        log = os.path.join(s.state, "organizer.log")
        proc = subprocess.Popen([os.path.join(wrappers, "ecce-organizer")],
                                env=dict(env, ECCE_TEST_ORGANIZER=cmds),
                                cwd=os.path.join(s.home, "bin"),
                                stdout=open(log, "w"), stderr=subprocess.STDOUT,
                                start_new_session=True)
        try:
            time.sleep(20)
            #  1iep holds the ligand in both chains, so set-up asks whether
            #  the other copies come out of the receptor (#1444).  Answer it
            #  before the file is opened, or the question waits for a click
            #  that never comes.  "no" keeps the receptor this test was
            #  written against, so it still measures bonds and nothing else.
            #  Every command echoes itself when the Organizer has carried it
            #  out, so each step waits for its own answer instead of for a
            #  guessed number of seconds.  Splitting 1IEP (4 710 atoms) takes
            #  as long as the machine takes; with a fixed delay this test
            #  failed as though the split were broken whenever the host was
            #  busy with another test.
            def step(text, timeout=240):
                open(cmds, "a").write(text + "\n")
                marker = "ECCE_TEST_ORGANIZER: " + text + ":"
                for _ in range(timeout):
                    if proc.poll() is not None:
                        return False
                    if marker in open(log, errors="replace").read():
                        return True
                    time.sleep(1)
                say("    step timed out: " + text[:120])
                return False

            for one in ("docksetup split yes", "docksetup copies no",
                        "docksetup file " + PDB,
                        "docksetup open receptor", "docksetup info",
                        "answer ok"):
                if not step(one):
                    break
            #  Create answers before the structure is written, and the
            #  Organizer is killed below: too short a wait here stores a
            #  calculation with no structure in it, which the Builder then
            #  opens as an empty frame.
            size = 0
            for _ in range(120):
                size = storedBytes(project)
                if size > 50000:
                    break
                time.sleep(1)
            say("    project holds %d bytes after %ds" % (size, _ + 1))
            time.sleep(5)
        finally:
            if proc.poll() is None:
                try:
                    os.killpg(proc.pid, 15)
                    proc.wait(timeout=20)
                except (OSError, subprocess.TimeoutExpired):
                    pass
        orglog = open(log, errors="replace").read()
        #  When a step produces no line at all, what matters is whether the
        #  Organizer was still alive to read it.
        say("    organizer: exit=%s, %d lines" % (proc.poll(), len(orglog.splitlines())))
        for line in orglog.splitlines()[-25:]:
            say("      | " + line[:200])
        info = re.search(r"docksetup info: (.*)", orglog)
        check(info is not None and "1iep-receptor" in info.group(1) and
              "1iep-ligand" in info.group(1),
              "the split put receptor and ligand in the pickers",
              info.group(1) if info else orglog)
        calc = os.path.join(project, "docking")
        if not check(os.path.isdir(calc), "Create made the docking calculation",
                     orglog):
            return 1

        #  allowUnknown: the bond count of the structure comes from `bondlen`,
        #  which every build has, so an older Builder without `drawnbonds`
        #  still reaches the assertion this test is about.
        out, _shots = bo.runScript(
            s, display, env, wrappers, ["-context", "file://" + calc],
            ["wait 12000", "background 1 1 1", "bondlen", "drawnbonds",
             "shot docking", "addhydrogens", "wait 10000", "quit"],
            png, "dock", allowUnknown=True)
        for line in out.splitlines():
            if "bondlen" in line or "drawnbonds" in line:
                say("    " + line.strip()[:200])
        held = re.search(r"BUILDER: bondlen bonds=(\d+)", out)
        drawn = re.search(r"BUILDER: drawnbonds drawn=(\d+) of (\d+)", out)
        #  1IEP split into receptor and ligand: 4617 + 41 bonds.  The receptor
        #  is most of them, and it is the half that was stored without any.
        check(held is not None and int(held.group(1)) > 4000,
              "the stored structure has the receptor's bonds as well as the "
              "ligand's (got %s)" % (held.group(1) if held else "no count"),
              out[-800:])
        check(drawn is not None and int(drawn.group(1)) > 4000,
              "the 3-D view draws them (got %s)"
              % (drawn.group(1) if drawn else "no count"), out[-800:])
        if held and drawn:
            check(int(drawn.group(1)) == int(drawn.group(2)) ==
                  int(held.group(1)),
                  "no bond is dropped between the structure and the scene",
                  "held=%s drawn=%s of %s" % (held.group(1), drawn.group(1),
                                              drawn.group(2)))
        #  The hand round's route to #1443: Add Hydrogens on the receptor as
        #  docking set-up stored it (waters still in, bonds restored rather
        #  than read from CONECT), not on a PDB imported into the Builder --
        #  that one leaves no open bonds at all.
        addh = re.search(r"BUILDER: addhydrogens h=(\d+) added=(\d+) "
                         r"nubs=(\d+) in(.*)", out)
        say("    %s" % (addh.group(0)[:200] if addh else "no addhydrogens line"))
        check(addh is not None, "Add Hydrogens ran on the stored receptor",
              out[-800:])
        if addh:
            #  nubs=0 on an empty structure says nothing: there must be a
            #  structure with hydrogens in it before the count means anything.
            check(int(addh.group(1)) > 3000,
                  "Add Hydrogens had a structure to work on (h=%s)"
                  % addh.group(1), out[-800:])
            check(int(addh.group(3)) == 0,
                  "Add Hydrogens leaves no open bond on the stored receptor "
                  "(#1443): got %s, in %s"
                  % (addh.group(3), addh.group(4).strip()), out[-800:])

        #  The same, under each global style and both orders, on this route.
        img = os.environ.get("ECCE_ADDH_IMAGES", "/tmp/addh-1443") + "/dock"
        os.makedirs(img, exist_ok=True)
        for script, name in addh_styles.cases(["wait 12000"], img, "dock"):
            sout, _s = bo.runScript(
                s, display, env, wrappers, ["-context", "file://" + calc],
                script, png, name, allowUnknown=True)
            with open(os.path.join(img, name + ".log"), "w") as fh:
                fh.write(sout)
        bad, rep = addh_styles.judge(img, "dock")
        for line in rep:
            say("    " + line)
        for line in bad:
            check(False, line)

    finally:
        if display is not None:
            display.__exit__(None, None, None)
        s.stop()
    print("FAILED: " + ", ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
