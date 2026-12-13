#!/usr/bin/env python3
"""Cartoon chosen a second time draws, and the Builder survives it (#1427).

1IEP in the Builder: Cartoon, Stick, black background, Cartoon.  The second
Cartoon crashed the Builder.  Checks that the script reaches its end and
that the second Cartoon puts a picture on the screen that differs from Stick.

    tests/apps/cartoon_twice_test.py [--build build-cmake] [--png DIR] [--keep]

ECCE_TEST_GDB=1 runs the Builder under gdb, so a crash leaves a backtrace in
the log.  Exit status 77 (skip) without Xvfb, the PDB entry or the build.
"""
import argparse
import os
import shutil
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
from vina_viewer_test import complexPdb  # noqa: E402

CHECKS = checks.Checks(5, "Cartoon twice")
check = CHECKS

# A drawn 1IEP chain fills tens of thousands of viewer pixels; an empty
# viewer has none, and Cartoon against Stick changes most of them.
MINLIT = 5000
MINDIFF = 5000


def lit(path):
    """Viewer pixels that are not the black background."""
    from PIL import Image
    import numpy
    img = Image.open(path)
    box = bo.viewerBox(img)
    if box is None:
        return -1
    p = numpy.asarray(img.convert("L").crop(box)).astype(int)
    return int((p > 40).sum())


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", default=os.path.join(REPO, "build-cmake"))
    ap.add_argument("--pdb", default=os.path.join(REPO, "tests", "dock", "fixtures", "1iep.pdb"))
    ap.add_argument("--keep", action="store_true")
    ap.add_argument("--png", help="keep the pictures here")
    args = ap.parse_args()
    build = os.path.abspath(args.build)
    if not shutil.which("Xvfb"):
        harness.skip("Xvfb is not installed")
    if not os.path.exists(args.pdb):
        harness.skip("the PDB entry %s is not here" % args.pdb)
    harness.prerequisites(build, ())
    for exe in bo.GUI:
        if not os.access(os.path.join(build, exe), os.X_OK):
            harness.skip("%s is not built in %s" % (exe, build))
    import xdisplay

    s = harness.Session(build, "cartoon2", {"Vina": shutil.which("vina") or "/bin/true"},
                        local=True, keep=args.keep)
    for exe in bo.GUI:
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
    complexPdb(args.pdb, cplx)

    png = os.path.join(s.state, "png")
    os.makedirs(png, exist_ok=True)
    display = None
    try:
        if not s.services(True):
            check(False, "services came up")
            return CHECKS.report()
        name = "cartoon2-%d" % int(time.time())
        stub = os.path.join(work, name + ".vinain")
        open(stub, "w").write("# placeholder\n")
        url, out = s.create(name, "vina_es", stub, "vina.vinain", rundir,
                            extra=("procs=2", "code=Vina", "pdb=" + cplx))
        if not check(url is not None, "calculation created"):
            say(out)
            return CHECKS.report()
        display = xdisplay.Display().__enter__()
        env = s.env({"DISPLAY": display.name, "GTK_THEME": "Adwaita",
                     "HOME": s.state, "ECCE_REALUSERHOME": s.state})
        text, shots = bo.runScript(
            s, display, env, wrappers, ["-context", url],
            ["wait 2000",
             "style Cartoon", "viewall", "wait 1500",
             "style Stick", "wait 1000",
             "background 0 0 0", "viewall", "wait 1500", "shot stick",
             "style Cartoon", "viewall", "wait 1500", "shot cartoon",
             "quit"], png, "cartoon2")
        if args.png:
            os.makedirs(args.png, exist_ok=True)
            for f in shots.values():
                shutil.copy(f, args.png)
        crashed = "SIGSEGV" in text or "Segmentation fault" in text
        survived = "ECCE_BUILDER_SCRIPT: quit" in text and not crashed
        if not check(survived, "the Builder survived the second Cartoon"):
            say("\n".join(text.splitlines()[-60:]))
        if not check("stick" in shots and "cartoon" in shots,
                     "both pictures were taken: %s" % " ".join(sorted(shots))):
            return CHECKS.report()
        n = lit(shots["cartoon"])
        say("    second Cartoon: %d lit pixels" % n)
        check(n > MINLIT, "the second Cartoon draws: %d lit pixels" % n)
        d = bo.differs(shots["stick"], shots["cartoon"])
        say("    Stick -> Cartoon: %d pixels changed" % d)
        check(d > MINDIFF, "the second Cartoon is not the Stick picture: %d pixels" % d)
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()
    return CHECKS.report()


if __name__ == "__main__":
    sys.exit(main())
