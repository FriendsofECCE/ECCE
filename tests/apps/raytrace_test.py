#!/usr/bin/env python3
"""
Ray-traced pictures drawn by ECCE itself (File > Ray-traced Image (PNG)...),
through the Builder-script command "raytrace" on the water example:

  structure   draft pictures of the ball-and-stick water: the size asked
              for, white corners with `white`, a red oxygen, something drawn;
              `outline` adds black pixels; an unknown word fails.
  orbital     the HOMO computed in the MOs panel, as a scene script hands the
              command over: the lobes are in the picture, and the 1200 x 900
              picture at good quality reports its time (log line
              "BUILDER: raytrace ...").
  bonds       ethene and benzene from SMILES in an empty Builder, ball and
              stick, before and after Options > Advanced > Show Bond Orders
              Used by Clean: one run of drawn pixels across the C=C, then two,
              in the ray-traced picture and the viewer's, with the carbons
              where the viewer projects them (atompos).

Same installed tree and isolation as saveimage_test.py (ECCE_TEST_HOME,
ECCE_TEST_WRAPPERS).  Exit 77 (skip) without them.  The pictures are kept in
RAYTRACE_KEEP, or else in raytrace-pictures beside
$ECCE_TEST_HOME (or in the temporary folder).
"""

import os
import re
import shutil
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps       # noqa: E402
import fixture    # noqa: E402
import run_tests  # noqa: E402
from ecceqm_builder_test import installLocal   # noqa: E402

CALCS = {"water": os.path.join(HERE, "fixtures", "calc-water-opt")}
SCRIPT = """raytrace {out}/water-draft.png 320 240 draft white
raytrace {out}/water-outline.png 320 240 draft white outline noao
raytrace {out}/water-bad.png 320 240 sparkly
raytrace {out}/water-cancel.png 1600 1200 best cancel
quit
"""
SCENE = """windowsize 900 700
background 1 1 1
viewall
moselect 5
mopanel compute
hold 2
raytrace {out}/homo-draft.png 480 360 draft
raytrace {out}/homo-good.png 1200 900 good white
saveimage {out}/homo-viewer.png 1 white
raytrace {out}/homo-ray.png 1x plain white nofit
"""


BONDS = """wait 3000
background 1 1 1
smiles {smiles}
wait 1500
style Ball And Stick
viewpos 0 0
atompos 1
atompos 2
raytrace {out}/{name}-single-ray.png 1x plain white nofit
menu Options|Show Bond Orders Used by Clean
wait 1000
saveimage {out}/{name}-viewer.png 1 white
raytrace {out}/{name}-ray.png 1x plain white nofit
quit
"""


def runsAcross(path, a, b):
    """Separate runs of drawn (not white) pixels met along the line through
    the middle of a-b, across it, over half the a-b distance."""
    from PIL import Image
    im = Image.open(path).convert("RGB")
    mx, my = (a[0] + b[0]) / 2.0, (a[1] + b[1]) / 2.0
    dx, dy = b[0] - a[0], b[1] - a[1]
    length = (dx * dx + dy * dy) ** 0.5
    if length < 10:
        return -1
    px, py = -dy / length, dx / length
    runs, inside = 0, False
    steps = int(length)
    for k in range(-steps // 2, steps // 2 + 1):
        x, y = int(round(mx + px * k * 0.5)), int(round(my + py * k * 0.5))
        if not (0 <= x < im.size[0] and 0 <= y < im.size[1]):
            continue
        drawn = not white(*im.getpixel((x, y)))
        if drawn and not inside:
            runs += 1
        inside = drawn
    return runs


def checkBonds(out, log, name):
    """Ethene: one bond cylinder across the C=C before Show Bond Orders,
    two after, in the ray-traced picture and the viewer's; the carbons sit
    where the viewer puts them."""
    p = []
    origin = re.findall(r"BUILDER: viewpos 0 at (-?\d+) (-?\d+)", log)
    atoms = re.findall(r"BUILDER: atompos \d at (-?\d+) (-?\d+)", log)
    if not origin or len(atoms) < 2:
        return ["no atom positions in the log"]
    ox, oy = int(origin[0][0]), int(origin[0][1])
    a, b = [(int(x) - ox, int(y) - oy) for x, y in atoms[:2]]
    try:
        single = runsAcross(os.path.join(out, name + "-single-ray.png"), a, b)
        double = runsAcross(os.path.join(out, name + "-ray.png"), a, b)
        view = runsAcross(os.path.join(out, name + "-viewer.png"), a, b)
        from PIL import Image
        im = Image.open(os.path.join(out, name + "-ray.png")).convert("RGB")
        carbons = [im.getpixel(q) for q in (a, b)
                   if 0 <= q[0] < im.size[0] and 0 <= q[1] < im.size[1]]
    except OSError as e:
        return ["missing picture: %s" % e]
    print("      %s: C at %s %s; runs across C=C: single %d, double %d, viewer %d; "
          "ray pixels at C %s" % (name, a, b, single, double, view, carbons))
    if view != 2:
        p.append("the viewer does not draw two cylinders (%d runs)" % view)
    if single != 1:
        p.append("the single-bond picture has %d runs across C=C" % single)
    if double != 2:
        p.append("the ray-traced double bond has %d runs, not 2" % double)
    if len(carbons) != 2 or any(white(*c) for c in carbons):
        p.append("the carbons are not where the viewer draws them")
    return p


def counts(path, tests):
    """Number of pixels for which each test (r, g, b) -> bool holds."""
    from PIL import Image
    im = Image.open(path).convert("RGB")
    n = [0] * len(tests)
    for p in im.getdata():
        for i, t in enumerate(tests):
            if t(*p):
                n[i] += 1
    return im.size, n


def white(r, g, b):
    return r > 250 and g > 250 and b > 250


def red(r, g, b):
    return r > 140 and g < 100 and b < 100


def black(r, g, b):
    return r < 30 and g < 30 and b < 30


def lobe(r, g, b):
    # The two lobe colours are saturated: far from grey and from white.
    return max(r, g, b) - min(r, g, b) > 60 and not red(r, g, b)


def checkStructure(out, log):
    p = []
    try:
        size, (w, o) = counts(os.path.join(out, "water-draft.png"), (white, red))
        size2, (w2, k2) = counts(os.path.join(out, "water-outline.png"), (white, black))
        _, (k1,) = counts(os.path.join(out, "water-draft.png"), (black,))
    except OSError as e:
        return ["missing picture: %s" % e]
    total = size[0] * size[1]
    print("      water draft %s: %d white, %d red px; outline: %d black (%d without)"
          % (size, w, o, k2, k1))
    if size != (320, 240) or size2 != (320, 240):
        p.append("pictures are %s and %s, not 320x240" % (size, size2))
    if w > total - 800:
        p.append("almost nothing drawn (%d of %d px white)" % (w, total))
    if w < total // 3:
        p.append("the white background is missing (%d of %d px)" % (w, total))
    if o < 60:
        p.append("no red oxygen (%d px)" % o)
    if k2 < k1 + 60:
        p.append("outline added no black lines (%d -> %d px)" % (k1, k2))
    if not re.search(r"raytrace 320x240 glossy draft: \d+ primitives, 1 samples a pixel", log):
        p.append("no BUILDER: raytrace log line")
    if os.path.exists(os.path.join(out, "water-cancel.png")) or "BUILDER: raytrace cancelled" not in log:
        p.append("a cancelled picture was written or not reported")
    if "raytrace: unknown option sparkly" not in log:
        p.append("an unknown word did not fail")
    if os.path.exists(os.path.join(out, "water-bad.png")):
        p.append("a picture was written for an unknown word")
    return p


def checkOrbital(out, log):
    p = []
    try:
        size, (lb, w) = counts(os.path.join(out, "homo-draft.png"), (lobe, white))
        size2, (lb2, w2) = counts(os.path.join(out, "homo-good.png"), (lobe, white))
    except OSError as e:
        return ["missing picture: %s" % e]
    print("      homo draft %s: %d lobe px; good %s: %d lobe px, %d white"
          % (size, lb, size2, lb2, w2))
    if size != (480, 360) or size2 != (1200, 900):
        p.append("pictures are %s and %s" % (size, size2))
    if lb < 2000:
        p.append("no lobes in the draft picture (%d px)" % lb)
    if lb2 < 4 * lb:
        p.append("the 1200x900 picture has %d lobe px, the 480x360 one %d" % (lb2, lb))
    if w2 < 1200 * 900 // 4:
        p.append("the white background is missing in the good picture")
    m = re.search(r"BUILDER: raytrace 1200x900 glossy good: (\d+) primitives, 16 samples a pixel, "
                  r"(\d+) threads, ([0-9.]+) s", log)
    if not m:
        p.append("no timing line for the good picture")
    else:
        print("      1200x900 good: %s primitives, %s threads, %s s"
              % (m.group(1), m.group(2), m.group(3)))
    if "FAIL" in log:
        p.append("a scene command failed")
    return p


def keep(out):
    # Beside the installed tree under test, else in the temporary folder.
    home = os.environ.get("ECCE_TEST_HOME")
    dest = os.environ.get("RAYTRACE_KEEP") or os.path.join(
        os.path.dirname(home.rstrip("/")) if home else tempfile.gettempdir(), "raytrace-pictures")
    os.makedirs(dest, exist_ok=True)
    for f in os.listdir(out):
        if f.endswith(".png"):
            shutil.copy(os.path.join(out, f), dest)
    print("      pictures kept in %s" % dest)


def main():
    try:
        import PIL  # noqa: F401
    except ImportError:
        print("SKIP: Pillow is not installed")
        return 77

    def checkApp(display, name, results, verbose=False):
        folder = os.path.join(fixture.stateDir(), "raytrace-localdata")
        urls = installLocal(folder, CALCS)
        os.environ["ECCE_LOCAL_DATA"] = folder
        restore = fixture.settleUpgradeNotices()
        try:
            out = os.path.join(folder, "shots")
            shutil.rmtree(out, ignore_errors=True)
            os.makedirs(out, exist_ok=True)

            script = os.path.join(folder, "bscript")
            with open(script, "w") as h:
                h.write(SCRIPT.format(out=out))
            result = apps.run(display, "builder", args=("-context", urls["water"]),
                              windowTimeout=240, settle=300,
                              env={"ECCE_BUILDER_SCRIPT": script})
            log = result.log or ""
            problems = checkStructure(out, log)
            print("%s  raytrace structure%s" % ("ok  " if not problems else "FAIL",
                                                "" if not problems else ": " + "; ".join(problems)))
            if problems:
                print("\n".join(l for l in log.splitlines()
                                if "SCRIPT" in l or "raytrace" in l)[-2000:])
                results.fail("raytrace_structure", "; ".join(problems))

            scene = os.path.join(folder, "scene")
            with open(scene, "w") as h:
                h.write(SCENE.format(out=out))
            result = apps.run(display, "builder", args=("-context", urls["water"]),
                              windowTimeout=240, settle=300,
                              env={"ECCE_OPEN_PANEL": "MOs",
                                   "ECCE_VIEWER_SCENE": scene,
                                   "ECCE_VIEWER_SCENE_OUT": out,
                                   "ECCE_VIEWER_SCENE_HOLD": "5"})
            log = result.log or ""
            problems = checkOrbital(out, log)
            print("%s  raytrace orbital%s" % ("ok  " if not problems else "FAIL",
                                              "" if not problems else ": " + "; ".join(problems)))
            if problems:
                print("\n".join(l for l in log.splitlines()
                                if "SCENE" in l or "FAIL" in l or "raytrace" in l)[-2000:])
                results.fail("raytrace_orbital", "; ".join(problems))

            # Multiple bonds in an empty Builder: ethene checked, benzene
            # kept as a picture.
            for mol, smiles in (("ethene", "C=C"), ("benzene", "c1ccccc1")):
                script = os.path.join(folder, "bonds-" + mol)
                with open(script, "w") as h:
                    h.write(BONDS.format(out=out, name=mol, smiles=smiles))
                result = apps.run(display, "builder", windowTimeout=240, settle=300,
                                  env={"ECCE_BUILDER_SCRIPT": script})
                log = result.log or ""
                if mol != "ethene":
                    continue
                problems = checkBonds(out, log, mol)
                if "FAIL" in log:
                    problems.append("a script command failed")
                print("%s  raytrace double bond%s" % ("ok  " if not problems else "FAIL",
                                                      "" if not problems else ": " + "; ".join(problems)))
                if problems:
                    print("\n".join(l for l in log.splitlines()
                                    if "SCRIPT" in l or "FAIL" in l or "raytrace" in l
                                    or "pos " in l)[-2000:])
                    results.fail("raytrace_double_bond", "; ".join(problems))
            keep(out)
        finally:
            restore()
            os.environ.pop("ECCE_LOCAL_DATA", None)

    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "builder"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
