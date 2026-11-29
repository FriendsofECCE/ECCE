#!/usr/bin/env python3
"""Residue labels are readable on the white background (#1357).

1IEP in the Builder, white background, labels off then on.  In the default
style and in Cartoon (whose colour scheme has its own ChemColor node) the
labels must add dark pixels: white-on-white adds none.

    tests/apps/residue_label_colour_test.py [--build build-cmake] [--png DIR] [--keep]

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
from vina_viewer_test import complexPdb  # noqa: E402

CHECKS = checks.Checks(6, "residue label colour")
check = CHECKS


MINDARK = 150


def darker(off, on):
    """Viewer pixels that are light with labels off and dark with them on."""
    from PIL import Image
    import numpy
    a, b = Image.open(off), Image.open(on)
    box = bo.viewerBox(a)
    if box is None or a.size != b.size:
        return -1
    pa = numpy.asarray(a.convert("L").crop(box)).astype(int)
    pb = numpy.asarray(b.convert("L").crop(box)).astype(int)
    return int(((pa > 200) & (pb < 110)).sum())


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

    s = harness.Session(build, "reslabel", {"Vina": shutil.which("vina") or "/bin/true"},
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

    os.makedirs(os.path.join(s.state, "png"), exist_ok=True)
    display = None
    try:
        if not s.services(True):
            check(False, "services came up")
            return CHECKS.report()
        name = "reslabel-%d" % int(time.time())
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
             "background 1 1 1",
             "display residuelabels off",
             "wait 1500", "shot d0",
             "display residuelabels on",
             "wait 2500", "shot d1",
             "display residuelabels off",
             "style Cartoon",
             "viewall",
             "wait 2500", "shot c0",
             "display residuelabels on",
             "wait 2500", "shot c1",
             "quit"], os.path.join(s.state, "png"), "reslabel")
        png = os.path.join(s.state, "png")
        shots = {n: os.path.join(png, "reslabel-%s.png" % n) for n in ("d0", "d1", "c0", "c1")}
        if args.png:
            os.makedirs(args.png, exist_ok=True)
            for n, f in shots.items():
                if os.path.exists(f):
                    shutil.copy(f, os.path.join(args.png, "labels-%s.png" % n))
        check(all(os.path.exists(f) for f in shots.values()), "four pictures were taken")
        if all(os.path.exists(f) for f in shots.values()):
            for off, on, what in (("d0", "d1", "default style"), ("c0", "c1", "Cartoon")):
                n = darker(shots[off], shots[on])
                say("    %s: %d pixels turned dark" % (what, n))
                check(n > MINDARK, "%s: residue labels are dark on white: %d pixels" % (what, n))
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()
    return CHECKS.report()


if __name__ == "__main__":
    sys.exit(main())
