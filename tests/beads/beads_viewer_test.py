#!/usr/bin/env python3
"""Beads in the Viewer (#1202): the scene as ECCE draws it, on a private Xvfb.

A melt of one bead type is coloured by chain, one of two types by type; radius,
name and place come from the structure; an atom's look does not change when a
structure with beads was opened before. With --time, 100 chains of 50 beads are
turned and the time per frame printed beside that of 5184 atoms of water.

    beads_viewer_test.py <viewer-scenes> [--out DIR] [--time]
"""
import argparse
import os
import re
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path[:0] = [HERE, os.path.join(ROOT, "tests", "apps")]
import melt         # noqa: E402
import xdisplay     # noqa: E402

TWO = (("SX4eh", 0.45, 1.0, "#3070c0"), ("W", 0.6, 2.0, "#c03020"))
failures = []


def check(ok, what, detail=""):
    print("%s  %s%s" % ("ok  " if ok else "FAIL", what, "" if ok or not detail else ": %s" % (detail,)))
    if not ok:
        failures.append(what)
    return ok


def scene(binary, display, work, system, script):
    path = os.path.join(work, "script")
    with open(path, "w") as h:
        h.write(script)
    env = dict(os.environ, DISPLAY=":%d" % display.number, LIBGL_ALWAYS_SOFTWARE="1",
               GDK_BACKEND="x11", ECCE_HOME=ROOT, ECCE_REALUSERHOME=work, HOME=work,
               XDG_CACHE_HOME=os.path.join(work, "cache"))
    env.pop("WAYLAND_DISPLAY", None)
    r = subprocess.run([binary, work, path, system], env=env, capture_output=True, text=True,
                       timeout=300)
    return check(r.returncode == 0, "scene %s" % os.path.basename(system), (r.stdout + r.stderr)[-1500:])


def rows(work, name):
    out = []
    with open(os.path.join(work, name + ".txt")) as h:
        for line in h:
            m = re.match(r"(\S+) '(.*?)' (.*)", line)
            v = [float(x) for x in m.group(3).split()]
            out.append((m.group(1), m.group(2), v[:3], v[3], tuple(v[4:])))
    return out


def pixels(work, name):
    from PIL import Image
    im = Image.open(os.path.join(work, name + ".ppm")).convert("RGB")
    return im.size, im.getcolors(im.size[0] * im.size[1])


def hue(colours, rgb):
    """Pixels whose colour is the wanted one, darker or lighter by shading."""
    n = 0
    for count, c in colours:
        top = max(c)
        if top > 60 and all(abs(c[k] / top - rgb[k] / max(rgb)) < 0.12 for k in range(3)):
            n += count
    return n


def solvated(melt, chains, length, waters):
    """A melt of the first type of TWO with single beads W beside it."""
    lines = melt.mvm(chains, length, types=TWO).splitlines()
    n = chains * length
    at = {line.split(":")[0]: k for k, line in enumerate(lines) if ":" in line}
    lines[at["bead_list"] + 1:at["bead_list"] + 1 + n] = ["1"] * n + ["2"] * waters
    water = ["X %.4f %.4f %.4f" % (1.5 * (k % 6), 1.5 * (k // 6), 6.0) for k in range(waters)]
    start = at["atom_list"] + 1
    lines[start + n:start + n] = water
    lines[at["num_atoms"]] = "num_atoms: %d" % (n + waters)
    return "\n".join(lines) + "\n"


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("binary")
    ap.add_argument("--out")
    ap.add_argument("--time", action="store_true")
    a = ap.parse_args()
    binary = os.path.abspath(a.binary)
    if not os.access(binary, os.X_OK):
        print("SKIP  viewer-scenes is not built")
        return 77
    try:
        import PIL      # noqa: F401
        xdisplay.findXvfb()
    except (ImportError, xdisplay.DisplayUnavailable) as err:
        print("SKIP  %s" % err)
        return 77
    with tempfile.TemporaryDirectory(prefix="beads-viewer-") as tmp, xdisplay.Display() as display:
        work = os.path.abspath(a.out) if a.out else tmp
        os.makedirs(work, exist_ok=True)

        def system(name, text):
            path = os.path.join(work, name + ".mvm")
            with open(path, "w") as h:
                h.write(text)
            return path
        small = system("small", melt.mvm(6, 8))
        if scene(binary, display, work, small,
                 "style Ball And Stick\nviewall\natomlook one\nsnap one\nstyle CPK\natomlook onecpk\n"
                 "snap onecpk\nstyle Ball And Stick\nlabels element\natomlook onelab\nsnap onelab\n"
                 "labels none\nmeasure 1 2\nsnap onemeas\npovray one\n"
                 #  Filled: in Ball And Stick a bond of another chain covers bead 48.
                 "style CPK\npick onepick 1 20 48\n"):
            one, cpk = rows(work, "one"), rows(work, "onecpk")
            colours = [r[4] for r in one]
            check(len(one) == 48 and all(len(set(colours[8 * c:8 * c + 8])) == 1 for c in range(6)) and
                  len(set(colours)) == 6, "one bead type: one colour per chain", sorted(set(colours)))
            check({r[0] for r in one} == {"A"}, "the type's name")
            check(all(abs(r[3] - 0.5) < 1e-4 for r in cpk) and all(0.1 < r[3] < 0.4 for r in one),
                  "radius 0.5 when filled, less as a ball", (cpk[0][3], one[0][3]))
            text = open(small).read().split("atom_list: \n")[1].splitlines()[:48]
            check(all(max(abs(float(x) - y) for x, y in zip(t.split()[1:], r[2])) < 1e-3
                      for t, r in zip(text, one)), "each bead at its place")
            size, seen = pixels(work, "onecpk")
            shown = {c: hue(seen, c) for c in set(colours)}
            check(sum(n > 40 for n in shown.values()) >= 5, "the chains' colours are in the picture", shown)
            check([r[1] for r in rows(work, "onelab")][:3] == ["A1", "A2", "A3"], "labels")
            check(pixels(work, "onelab")[1] != pixels(work, "one")[1] and
                  pixels(work, "onemeas")[1] != pixels(work, "one")[1], "labels and the distance are drawn")
            pov = open(os.path.join(work, "one.pov")).read()
            check(pov.count("sphere {") == 48 and pov.count("cylinder {") == 84 and "Ghost }" not in pov,
                  "POV-Ray file: 48 beads, 42 bonds in two halves", (pov.count("sphere {"), pov.count("cylinder {")))
            picks = open(os.path.join(work, "onepick.txt")).read().splitlines()
            check(len(picks) == 3 and all(re.search(r"selected \d+$", p) for p in picks), "beads can be picked", picks)
        #  Two chains of 6 in 30 single beads named W: the water starts hidden.
        text = solvated(melt, 2, 6, 30)
        wet = system("wet", text)
        if scene(binary, display, work, wet,
                 "style CPK\nviewall\natomlook wauto\nsnap wauto\npovray wauto\nwater on\natomlook won\n"
                 "snap won\nwater off\nstyle Ball And Stick\natomlook woff\nwater on\natomlook wagain\n"):
            auto, on, off, again = (rows(work, k) for k in ("wauto", "won", "woff", "wagain"))
            drawn = [[r[3] > 0 for r in t] for t in (auto, on, off, again)]
            check(drawn[0] == drawn[2] == [True] * 12 + [False] * 30, "water starts hidden, and hides again")
            check(all(drawn[1]) and all(drawn[3]), "water shown, also after a new style")
            check(len(auto) == 42 and [r[2] for r in auto] == [r[2] for r in on], "the structure keeps its water")
            red = tuple(int(TWO[1][3][k:k + 2], 16) / 255 for k in (1, 3, 5))
            shown = [hue(pixels(work, k)[1], red) for k in ("wauto", "won")]
            check(shown[0] == 0 and shown[1] > 100, "the picture without and with water", shown)
            check(open(os.path.join(work, "wauto.pov")).read().count("sphere {") == 12, "POV-Ray file without water")
        few = system("few", solvated(melt, 2, 6, 10))
        if scene(binary, display, work, few, "style CPK\natomlook few\n"):
            check(all(r[3] > 0 for r in rows(work, "few")), "less than half water stays")
        two = system("two", melt.mvm(4, 6, types=TWO))
        if scene(binary, display, work, two, "style CPK\nviewall\natomlook two\nsnap two\n"):
            look = {r[0]: (round(r[3], 3), r[4]) for r in rows(work, "two")}
            check(look == {"SX4eh": (0.45, (0.188, 0.439, 0.753)), "W": (0.6, (0.753, 0.188, 0.125))},
                  "two bead types: colour and radius of the type", look)
        chain = system("chain", melt.mvm(1, 10))
        if scene(binary, display, work, chain, "viewall\natomlook chain\nsnap chain\n"):
            check({r[4] for r in rows(work, "chain")} == {(0.188, 0.439, 0.753)}, "a single chain has its type's colour")
        if scene(binary, display, work, "water", "viewall\natomlook water\n"):
            w = rows(work, "water")
            check([r[0] for r in w] == ["O", "H", "H"] and w[0][4] != w[1][4] and w[0][3] > w[1][3],
                  "water as ever", w)
        if a.time:
            big = system("big", melt.mvm(100, 50))
            box = "viewall\n" + "".join("style %s\ntimeframes %s 60\n" % (s, "%s-" + k) for s, k in (
                ("CPK", "cpk"), ("Ball And Stick", "ball")))
            for name, what in (("big", big), ("waterbox", "waterbox")):
                if scene(binary, display, work, what, (box % (name, name)) + "snap %s\n" % name):
                    for k in ("cpk", "ball"):
                        print("time  %-8s %-4s %s" % (name, k, open(os.path.join(work, "%s-%s.txt" % (name, k))).read().strip()))
    print("%d failure(s)" % len(failures))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
