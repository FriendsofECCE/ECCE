#!/usr/bin/env python3
"""The Density Map of a long molecule fills its panel (#1433).

    densitymap_long_test.py DENSITYMAP_SHOT [--png DIR]

The paint function the Builder's panel uses draws dodecahexaene (15 x 3 A)
in a 400 x 500 panel: the frame covers at least half of it, no two tick
labels, legend values or atom labels overlap, and the outermost contour
closes inside the frame.  The same in a wide panel, with an orbital and with
the colour fill.  Ethene, a compact molecule, keeps u across, its whole
window, a tick at every Angstrom and the legend at the right.
Exit status 77 (skip) without Xvfb.
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.path.dirname(HERE), "apps"))
import xdisplay  # noqa: E402

LONG = os.path.join(HERE, "long-fixtures", "polyene")
COMPACT = os.path.join(HERE, "densitymap-fixtures", "ethene")
failures = []


def check(ok, what, detail=""):
    print("%s  %s%s" % ("ok  " if ok else "FAIL", what, "" if ok else ": %s" % (detail,)))
    if not ok:
        failures.append(what)


def overlaps(boxes):
    """Pairs of boxes with a common pixel."""
    bad = []
    for i, (na, a) in enumerate(boxes):
        for nb, b in boxes[i + 1:]:
            if (a[0] < b[0] + b[2] and b[0] < a[0] + a[2]
                    and a[1] < b[1] + b[3] and b[1] < a[1] + a[3]):
                bad.append((na, a, nb, b))
    return bad


class Picture(object):
    def __init__(self, shot, env, calc, png, size, extra=()):
        self.size = size
        run = subprocess.run([shot, calc, png, "--size", str(size[0]), str(size[1]),
                              "--layout"] + list(extra), env=env, text=True,
                             stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        self.log, self.boxes, self.turned, self.edge = run.stdout, {}, None, None
        self.ok, self.title = run.returncode == 0, ""
        for line in run.stdout.splitlines():
            f = line.split()
            if len(f) == 2 and f[0] == "turned":
                self.turned = f[1] == "1"
            elif f and f[0] == "title":
                self.title = " ".join(f[1:])
            elif len(f) == 2 and f[0] == "edge":
                self.edge = float(f[1])
            elif f and f[0] in ("frame", "xtick", "ytick", "legend", "side", "label") and len(f) >= 5:
                name = f[1] if f[0] == "label" else f[0]
                self.boxes.setdefault(f[0], []).append((name, tuple(int(n) for n in f[-4:])))

    def frame(self):
        return self.boxes["frame"][0][1]

    def cover(self):
        x, y, w, h = self.frame()
        return w * h / float(self.size[0] * self.size[1])


def judge(what, p, least):
    check(p.ok and "frame" in p.boxes, what + ": drawn", p.log[-600:])
    if "frame" not in p.boxes:
        return
    check(p.cover() >= least, "%s: the map covers at least %d %% of the panel"
          % (what, 100 * least), "%.1f %%" % (100 * p.cover()))
    for kind, name in (("xtick", "x tick labels"), ("ytick", "y tick labels"),
                       ("label", "atom labels"), ("legend", "legend values")):
        boxes = p.boxes.get(kind, [])
        if kind != "legend" or "legend" in p.boxes:
            check(len(boxes) >= 2 and not overlaps(boxes),
                  "%s: no two %s overlap (%d drawn)" % (what, name, len(boxes)),
                  overlaps(boxes)[:3])
    x, y, w, h = p.frame()
    check(all(b[0] >= x and b[1] >= y and b[0] + b[2] <= x + w and b[1] + b[3] <= y + h
              for _, b in p.boxes.get("label", [])), what + ": atom labels stay in the frame")
    carbons = [n for n, _ in p.boxes.get("label", []) if n.startswith("C")]
    check(len(carbons) >= 6, what + ": at least half of the carbons are named", carbons)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("shot")
    ap.add_argument("--png")
    args = ap.parse_args()
    out = args.png or tempfile.mkdtemp(prefix="ecce-densitylong-")
    os.makedirs(out, exist_ok=True)
    try:
        with xdisplay.Display() as display:
            env = display.env(dict(os.environ))

            def shot(name, calc, size, *extra):
                return Picture(os.path.abspath(args.shot), env, calc,
                               os.path.join(out, name + ".png"), size, extra)

            p = shot("long-tall", LONG, (400, 500))
            judge("400 x 500", p, 0.5)
            check(p.turned is True, "400 x 500: the long axis runs up the panel")
            check(p.edge is not None and p.edge < 1e-3,
                  "400 x 500: the outermost contour (0.001) closes in the window", p.edge)
            judge("400 x 500, orbital", shot("long-homo", LONG, (400, 500), "--mo", "homo",
                                             "--offset", "0.5"), 0.5)
            judge("400 x 500, filled", shot("long-fill", LONG, (400, 500), "--fill"), 0.5)
            p = shot("long-wide", LONG, (800, 420))
            judge("800 x 420", p, 0.35)
            check(p.turned is False, "800 x 420: the long axis runs across the panel")

            p = shot("compact", COMPACT, (400, 500))
            check(p.ok and p.turned is False and "legend" not in p.boxes,
                  "ethene: u across and the legend at the right", p.log[-600:])
            xs = [b[0] + b[2] / 2.0 for _, b in p.boxes.get("xtick", [])]
            x, y, w, h = p.frame()
            check(len(xs) >= 5 and w == 400 - 62 - 120, "ethene: a tick at every Angstrom, the "
                  "map as wide as before", (xs, w))
            #  The panel's own size on a 1366 x 768 screen.
            #  Off the plane: ethene's HOMO, a pi orbital, is zero in it.
            p = shot("low", COMPACT, (385, 240), "--mo", "homo", "--sum", "--offset", "0.5")
            side = [b for _, b in p.boxes.get("side", [])]
            check(p.ok and len(side) >= 4 and all(b[1] + b[3] <= 240 for b in side),
                  "385 x 240: the level names end inside the panel", side)
            check(p.title.startswith("MO ") and "\u2026" not in p.title and
                  "..." not in p.title and "not degenerate" in p.log,
                  "385 x 240: the title is whole, one orbital is not called a set",
                  (p.title, p.log[-600:]))
            p = shot("low-zero", COMPACT, (385, 240), "--mo", "homo", "--sum")
            side = [b for _, b in p.boxes.get("side", [])]
            check(p.ok and len(side) == 1 and side[0][0] + side[0][2] <= 385,
                  "385 x 240: \"zero in this plane\" ends inside the panel", side)
    except xdisplay.DisplayUnavailable as why:
        print("SKIP: %s" % why)
        return 77
    finally:
        if not args.png:
            shutil.rmtree(out, ignore_errors=True)
    print("%d problem(s)" % len(failures))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
