#!/usr/bin/env python3
"""The receptor surface (#1351), judged by rendered pixels, not by hook replies.

1IEP chain A is loaded; `receptor surface on` must change the picture by a large
number of pixels, `off` must restore it, and with a pocket selected on top of the
surface the pocket's magenta marker must still be visible through it.

    tests/apps/receptor_surface_test.py [--build build-cmake] [--png DIR]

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

CHECKS = checks.Checks(10, "receptor surface")
check = CHECKS


def ligandCentroid(pdb):
    xyz = [(float(l[30:38]), float(l[38:46]), float(l[46:54])) for l in open(pdb)
           if l.startswith("HETATM") and l[17:20] == "STI" and l[21] == "A"]
    return [sum(p[k] for p in xyz) / len(xyz) for k in range(3)]


def magenta(path):
    """Viewer pixels of the pocket marker's magenta (opaque dots, or the see-through
    ball over atoms); the selected lining atoms are the same hue, so this counts both."""
    from PIL import Image
    import numpy
    img = Image.open(path)
    box = bo.viewerBox(img)
    if box is None:
        return -1
    p = numpy.asarray(img.convert("RGB").crop(box)).astype(int)
    r, g, b = p[..., 0], p[..., 1], p[..., 2]
    return int(((r > 120) & (b > 90) & (g < 0.55 * r) & (g < 0.7 * b) & (abs(r - b) < 0.45 * r)).sum())


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", default=os.path.join(REPO, "build-cmake"))
    ap.add_argument("--pdb", default=os.path.join(REPO, "tests", "dock", "fixtures", "1iep.pdb"))
    ap.add_argument("--keep", action="store_true")
    ap.add_argument("--png", help="keep the pictures here")
    ap.add_argument("--dump", action="store_true", help="print the pictures base64 (host with no way back)")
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

    s = harness.Session(build, "recsurf", {"Vina": shutil.which("vina") or "/bin/true"},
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
    pngdir = os.path.join(s.state, "png")
    os.makedirs(pngdir, exist_ok=True)
    display = None
    try:
        if not s.services(True):
            check(False, "services came up")
            return CHECKS.report()
        name = "recsurf-%d" % int(time.time())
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
             "receptor surface info",
             "shot off",
             "receptor surface on",
             "wait 2000",
             "receptor surface info",
             "shot on",
             "receptor surface color residue",
             "wait 1000",
             "shot residue",
             "receptor surface transparency 80",
             "wait 500",
             "shot clear",
             "receptor surface menu seethrough",
             "wait 500",
             "shot see60",
             "receptor surface menu opaque",
             "wait 800",
             "receptor surface info",
             "shot opaque",
             "receptor surface menu seethrough",
             "receptor surface off",
             "wait 1000",
             "shot off2",
             "receptor surface menu show",
             "pockets",
             "wait 2000",
             "receptor surface menu opaque",
             "wait 800",
             "shot pocketopaque",
             "receptor surface menu seethrough",
             "wait 800",
             "wait 2000",
             "shot pocket",
             "receptor surface color pocket",
             "wait 1000",
             "shot lining",
             "quit"], pngdir, "recsurf")
        for line in text.splitlines():
            if "ECCE_BUILDER_SCRIPT: receptor" in line:
                say("    " + line.strip()[:300])
        info = re.findall(r"receptor surface info: surface=(\w+) vertices=(\d+) triangles=(\d+) atoms=(\d+) seconds=([\d.]+)", text)
        check(len(info) >= 2 and info[0][0] == "off" and info[1][0] == "on",
              "the surface is off, then on: %s" % info)
        if len(info) >= 2:
            check(int(info[1][1]) > 20000 and int(info[1][2]) > 40000,
                  "a real mesh was built: %s vertices, %s triangles from %s atoms in %s s"
                  % (info[1][1], info[1][2], info[1][3], info[1][4]))
        shot = {n: os.path.join(pngdir, "recsurf-%s.png" % n)
                for n in ("off", "on", "residue", "clear", "see60", "opaque", "pocket", "pocketopaque", "lining", "off2")}
        if args.png:
            os.makedirs(args.png, exist_ok=True)
            for n, f in shot.items():
                if os.path.exists(f):
                    shutil.copy(f, os.path.join(args.png, "surface-%s.png" % n))
        if args.dump:
            import base64
            for n, f in shot.items():
                if os.path.exists(f):
                    print("PNGB64 %s %s" % (n, base64.b64encode(open(f, "rb").read()).decode()))
        if check(all(os.path.exists(f) for f in shot.values()), "ten pictures were taken"):
            d = bo.differs(shot["off"], shot["on"])
            check(d > 15000, "the surface changes the picture: %d pixels differ" % d)
            d = bo.differs(shot["on"], shot["residue"])
            check(d > 5000, "colouring by residue changes it again: %d pixels" % d)
            d = bo.differs(shot["off"], shot["off2"])
            check(d < 2000, "turned off, the first picture is back: %d pixels differ" % d)
            d = bo.differs(shot["pocket"], shot["lining"])
            check(d > 3000, "colouring by pocket lining changes the picture: %d pixels" % d)
            d = bo.differs(shot["see60"], shot["opaque"])
            check(d > 15000, "opaque differs from the 60%% picture: %d pixels" % d)
            mo = magenta(shot["pocketopaque"])
            check(mo < 0.25 * magenta(shot["pocket"]),
                  "an opaque surface hides most of the pocket marker (expected; %d vs %d see-through)"
                  % (mo, magenta(shot["pocket"])))
            m = magenta(shot["pocket"])
            check(m > 150, "the selected pocket's marker shows through the surface: %d pixels" % m)
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()
    return CHECKS.report()


if __name__ == "__main__":
    sys.exit(main())
