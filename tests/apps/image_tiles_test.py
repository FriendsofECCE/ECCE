#!/usr/bin/env python3
"""Saved pictures hold every sphere, whole, however the picture is rendered.

Atoms of two sizes, K and N, lie in a plane. The small ones are
narrower than 1 % of the picture: each must be in the picture at 1x and 2x.
The same picture rendered in small tiles must equal the one rendered at once,
with no sphere cut where two tiles meet.

    image_tiles_test.py [--build build] [--shots DIR]

Exit status 77 (skip) without Xvfb, Pillow, numpy or the built Builder.
"""
import argparse
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path[:0] = [HERE, os.path.join(REPO, "tests", "launch")]

import builder_edit_bugs_test as eb  # noqa: E402
import builder_overlay_test as bo  # noqa: E402
import harness  # noqa: E402
from harness import say  # noqa: E402

try:
    import numpy as np
    from PIL import Image
except ImportError:
    harness.skip("Pillow or numpy is not installed")

check = eb.check
#  Far enough apart for no bond, and enough of them for the tree to split.
#  A row and a column of K lie just off the middle, where boxes of the culling tree meet.
LARGE = [("K", 17.6 * i - 89.0, 17.6 * j - 71.4) for i in range(11) for j in range(9)]
SMALL = [("N", 4.4 * i - 103.4, 4.4 * j - 85.8) for i in range(48) for j in range(40)]
SMALL = [a for a in SMALL if min((a[1] - b[1]) ** 2 + (a[2] - b[2]) ** 2 for b in LARGE) > 4.5 ** 2]


def scene():
    atoms = LARGE + SMALL
    out = ["title: atoms", "type: molecule", "num_atoms: %d" % len(atoms), "atom_info: symbol cart", "atom_list:"]
    return "\n".join(out + ["%s %.4f %.4f 0" % a for a in atoms]) + "\n"


def pixels(path):
    with Image.open(path) as im:
        return np.asarray(im.convert("RGB")).astype(int)


def large(a):
    return a[..., 0] - a[..., 1] > 40


def small(a):
    return (a[..., 2] - a[..., 0] > 50) & (a[..., 1] >= a[..., 0])


def spots(mask):
    """Number of connected areas of a mask."""
    left, n = set(map(tuple, np.argwhere(mask).tolist())), 0
    while left:
        n, todo = n + 1, [left.pop()]
        while todo:
            y, x = todo.pop()
            for p in ((y + 1, x), (y - 1, x), (y, x + 1), (y, x - 1)):
                if p in left:
                    left.remove(p)
                    todo.append(p)
    return n


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", default=os.path.join(REPO, "build-cmake"))
    ap.add_argument("--keep", action="store_true")
    ap.add_argument("--shots", help="keep the pictures here")
    args = ap.parse_args()
    build = os.path.abspath(args.build)
    if not shutil.which("Xvfb"):
        harness.skip("Xvfb is not installed")
    harness.prerequisites(build, ())
    if not os.access(os.path.join(build, "builder"), os.X_OK):
        harness.skip("builder is not built in %s" % build)
    import xdisplay

    s = harness.Session(build, "imagetiles", {}, local=True, keep=args.keep)
    for exe in bo.GUI:
        harness.link(os.path.join(build, exe), os.path.join(s.home, "bin", exe))
    wrappers = os.path.join(s.state, "wrappers")
    shutil.rmtree(wrappers, ignore_errors=True)
    shutil.copytree(os.path.join(build, "wrappers"), wrappers)
    for entry in os.listdir(wrappers):
        os.chmod(os.path.join(wrappers, entry), 0o755)
    shots = os.path.abspath(args.shots or os.path.join(s.state, "pictures"))
    os.makedirs(shots, exist_ok=True)
    structure = os.path.join(s.state, "atoms.mvm")
    with open(structure, "w") as h:
        h.write(scene())
    display = None
    try:
        if not s.services(True):
            check(False, "services came up")
            return 1
        xdisplay.SCREEN = "1280x1024x24"
        display = xdisplay.Display().__enter__()
        env = s.env({"DISPLAY": display.name, "GTK_THEME": "Adwaita",
                     "PATH": wrappers + os.pathsep + s.env()["PATH"]})

        def save(name, factors, extra=None):
            files = [os.path.join(shots, "%s%d.png" % (name, f)) for f in factors]
            eb.runBuilder(s, env, wrappers, name,
                          ["windowsize 1000 800", "wait 2000", "background 1 1 1", "style CPK",
                           "viewall", "wait 1000"] +
                          ["saveimage %s %d white" % p for p in zip(files, factors)] + ["quit"],
                          None, extra=extra, structure=structure)
            there = all(os.path.exists(f) for f in files)
            check(there, "pictures %s %s" % (name, list(factors)))
            return [pixels(f) for f in files] if there else None

        whole, tiled = save("whole", (1, 2)), None
        if whole:
            #  The render is twice the picture: a border between tiles lies just past the middle.
            h, w = whole[0].shape[:2]
            tiled = save("tiled", (1,), {"COIN_OFFSCREENRENDERER_TILEWIDTH": str(w // 2 + 1),
                                         "COIN_OFFSCREENRENDERER_TILEHEIGHT": str(h // 2 + 1)})
        if whole and tiled:
            for factor, a in zip((1, 2), whole):
                n = spots(large(a)), spots(small(a))
                check(n == (len(LARGE), len(SMALL)),
                      "%dx: %d large and %d small atoms of %d and %d" % (factor, *n, len(LARGE), len(SMALL)))
            check(whole[0].shape == tiled[0].shape, "in tiles: the same size")
            #  The large atoms alone: this fails for a cut, not for a small atom that is missing.
            cut = int((large(whole[0]) != large(tiled[0])).sum())
            check(cut < 10, "in tiles: %d pixels of the large atoms differ" % cut)
            #  Single pixels at the edge of a small atom may round differently; a seam is a row of them.
            off = int((np.abs(whole[0] - tiled[0]).max(axis=2) >= 20).sum())
            check(off < 50, "in tiles as at once: %d pixels differ" % off)
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()
    say("FAILED: " + "; ".join(eb.failures) if eb.failures else "PASSED")
    return 1 if eb.failures else 0


if __name__ == "__main__":
    sys.exit(main())
