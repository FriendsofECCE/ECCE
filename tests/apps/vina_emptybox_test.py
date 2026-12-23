#!/usr/bin/env python3
"""A search box placed around the parked ligand holds no receptor (#1423).

Docking set-up parks the ligand clear of the receptor, so selecting it and
using Tools > Docking Box Around Selection puts the box in open space; every
step used to report success and Vina docked into nothing.  1IEP chain A with
imatinib moved 60 A along x is stored as a Vina calculation; the Builder
script places the box from that selection and from a receptor selection, and
`vinaboxinfo` must give the non-ligand atom count inside the box, with the
warning on the empty one only.  The Calculation Editor's Verify must then
repeat it, which is the last point before submission.  No Vina run is needed.

    tests/apps/vina_emptybox_test.py [--build build-cmake] [--pdb 1iep.pdb] [--keep]

Exit status 77 (skip) without Xvfb, the PDB entry or the build.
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

import builder_overlay_test as bo  # noqa: E402
import checks  # noqa: E402
import harness  # noqa: E402
from harness import say  # noqa: E402
from vina_viewer_test import ask, complexPdb  # noqa: E402

CHECKS = checks.Checks(10, "vina empty box")
check = CHECKS

WARNING = "the search box holds only 0 receptor atoms"


def info(text, command):
    """The hook's answer to one script command."""
    found = re.findall(r"ECCE_BUILDER_SCRIPT: %s: (.*)" % re.escape(command), text)
    return found[-1].strip() if found else ""


def verifyInEditor(s, display, work, url, ligand, details=()):
    """The Calculation Editor's Verify on the calculation, as its findings."""
    cmdfile = os.path.join(work, "calced.cmd")
    open(cmdfile, "w").close()
    logpath = os.path.join(work, "calced.log")
    asked = {}
    env = s.env({"DISPLAY": display.name, "GTK_THEME": "Adwaita",
                 "ECCE_TEST_CALCED": cmdfile})
    wrappers = os.path.join(s.state, "wrappers")
    with open(logpath, "w") as log:
        proc = subprocess.Popen([os.path.join(wrappers, "ecce-calced"),
                                 "-context", url], env=env,
                                cwd=os.path.join(s.home, "bin"),
                                stdout=log, stderr=subprocess.STDOUT,
                                start_new_session=True)
        try:
            time.sleep(12)
            ask(cmdfile, logpath, proc, "runtype Docking (Vina)", asked)
            #  The run type dialog sends every widget's default a moment later
            #  and overwrites what `detail` set meanwhile; wait for it to land.
            for _ in range(60):
                landed = ask(cmdfile, logpath, proc,
                             "details ES.Runtype.Vina.BoxAuto", asked, 30) or ""
                if "ES.Runtype.Vina.BoxAuto=" in landed:
                    break
                time.sleep(1)
            ask(cmdfile, logpath, proc,
                "detail ES.Runtype.Docking.LigandAtoms " + ligand, asked)
            #  After the dialog's defaults have landed, so BoxAuto=0 and the
            #  box given here are what reach the deck.  A box placed in the
            #  Builder does not survive this: the dialog puts BoxAuto back,
            #  and the automatic box is drawn around the ligand again.
            for one in details:
                ask(cmdfile, logpath, proc, "detail " + one, asked)
            ask(cmdfile, logpath, proc, "save", asked, 300)
            return ask(cmdfile, logpath, proc, "verify", asked, 180) or ""
        finally:
            ask(cmdfile, logpath, proc, "quit", asked, 60)
            if proc.poll() is None:
                try:
                    os.killpg(proc.pid, 15)
                    proc.wait(timeout=20)
                except (OSError, subprocess.TimeoutExpired):
                    pass


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", default=os.environ.get(
        "ECCE_TEST_BUILD", os.path.join(REPO, "build-cmake")))
    ap.add_argument("--pdb", default=os.path.join(REPO, "tests", "dock", "fixtures", "1iep.pdb"))
    ap.add_argument("--keep", action="store_true")
    args = ap.parse_args()
    build = os.path.abspath(args.build)
    if not shutil.which("Xvfb"):
        harness.skip("Xvfb is not installed")
    if not os.path.exists(args.pdb):
        harness.skip("the PDB entry %s is not here" % args.pdb)
    harness.prerequisites(build, ())
    for exe in bo.GUI + ("calced",):
        if not os.access(os.path.join(build, exe), os.X_OK):
            harness.skip("%s is not built in %s" % (exe, build))
    import xdisplay

    s = harness.Session(build, "vinaempty", {"Vina": shutil.which("vina") or "/bin/true"},
                        local=True, keep=args.keep)
    for exe in bo.GUI + ("calced",):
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
    work = os.path.join(s.state, "decks")
    rundir = os.path.join(s.state, "run")
    os.makedirs(work, exist_ok=True)
    os.makedirs(rundir, exist_ok=True)
    cplx = os.path.join(work, "1iep-a.pdb")
    #  As docking set-up leaves it: the ligand parked clear of the receptor.
    first, last, _site = complexPdb(args.pdb, cplx, 60.0)
    ligand = "%d-%d" % (first, last)

    display = None
    try:
        if not s.services(True):
            check(False, "services came up")
            return CHECKS.report()
        name = "emptybox-%d" % int(time.time())
        stub = os.path.join(work, name + ".vinain")
        open(stub, "w").write("# placeholder\n")
        url, out = s.create(name, "vina_es", stub, "vina.vinain", rundir,
                            extra=("procs=2", "code=Vina", "pdb=" + cplx))
        if not check(url is not None, "calculation created"):
            say(out)
            return CHECKS.report()
        display = xdisplay.Display().__enter__()
        env = s.env({"DISPLAY": display.name, "GTK_THEME": "Adwaita"})
        text, _shots = bo.runScript(
            s, display, env, wrappers, ["-context", url],
            ["wait 8000",
             #  A box on the receptor first: the ligand is still unset, so the
             #  split finds it by itself, as it does for a box over a site.
             "selectatoms 1-200",
             "vinabox 2",
             "vinaboxinfo",
             #  Then the user's obvious move: select the parked ligand.
             "selectatoms " + ligand,
             "vinabox 5",
             "vinaboxinfo",
             "quit"], os.path.join(s.state, "png"), "vinaempty")
        for line in text.splitlines():
            if "ECCE_BUILDER_SCRIPT: " in line and "vinabox" in line:
                say("    " + line.strip()[:260])
        onsite = info(text, "vinabox 2")
        empty = info(text, "vinabox 5")
        m = re.search(r"receptor=(-?\d+)", onsite)
        check(bool(m) and int(m.group(1)) >= 10,
              "a box on the receptor reports its atoms: %s" % onsite[:120])
        check("warning" not in onsite, "and is not warned about")
        m = re.search(r"receptor=(-?\d+)", empty)
        check(bool(m) and int(m.group(1)) == 0,
              "the box around the parked ligand holds none: %s" % empty[:120])
        check(WARNING in empty and "Find Binding Pockets" in empty,
              "placing it warns and says what to select instead")
        #  Warn, never block: the box asked for is the box drawn.
        check(re.search(r"drawn=1 auto=0", empty) is not None,
              "the box is left placed")

        #  The last point before submission: the editor's Verify must say it
        #  too.  The deck carries no coordinates, so the editor judges this.
        said = verifyInEditor(s, display, work, url, ligand)
        say("    verify: " + said[:300])
        check("BAD|box|" in said, "Verify reports the box: %s" % said[:160])
        check("holds only 0 receptor atoms" in said,
              "and says the box holds no receptor")

        #  How big the box is, both ends (#1411).  The box is set in the
        #  editor rather than the Builder: the run type dialog puts BoxAuto
        #  back a moment after it opens, so a box placed in the Builder is
        #  replaced by the automatic one around the ligand before Verify
        #  ever sees it.
        CENTRE = ["ES.Runtype.Vina.BoxCenterX 19.8",
                  "ES.Runtype.Vina.BoxCenterY 49.6",
                  "ES.Runtype.Vina.BoxCenterZ 1.6"]
        big = ["ES.Runtype.Vina.BoxAuto 0"] + CENTRE + [
            "ES.Runtype.Vina.BoxSizeX 100", "ES.Runtype.Vina.BoxSizeY 100",
            "ES.Runtype.Vina.BoxSizeZ 100"]
        said = verifyInEditor(s, display, work, url, ligand, big)
        say("    verify (100 A box): " + said[:300])
        check("UNSURE|boxsize|" in said and "27000" in said,
              "Verify reports an oversized box: %s" % said[:200])

        #  The other end: narrower than the ligand's own span, so most
        #  orientations cannot be placed at all.
        small = ["ES.Runtype.Vina.BoxAuto 0"] + CENTRE + [
            "ES.Runtype.Vina.BoxSizeX 6", "ES.Runtype.Vina.BoxSizeY 6",
            "ES.Runtype.Vina.BoxSizeZ 6"]
        said = verifyInEditor(s, display, work, url, ligand, small)
        say("    verify (6 A box): " + said[:300])
        check("UNSURE|boxsize|" in said and "at its narrowest" in said,
              "Verify reports a box narrower than the ligand: %s" % said[:200])

    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()
    return CHECKS.report()


if __name__ == "__main__":
    sys.exit(main())
