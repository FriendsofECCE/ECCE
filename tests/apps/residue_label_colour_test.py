#!/usr/bin/env python3
"""Residue labels are readable on the white background (#1357).

1IEP in the Builder, labels off then on: in the state the Builder opens in
(white background), then after choosing another style on white; the labels
must add dark pixels there, white-on-white adds none.  A control on black
shows that the labels are drawn at all.  Water is never labelled and no two
labels overlap on screen (#1437).  Cartoon must draw its labels on white,
chosen before any background change, and on black (#1362): it has its own
colour node and its own label pass.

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

CHECKS = checks.Checks(11, "residue label colour")
check = CHECKS


MINDARK = 150


def whiteViewerBox(img):
    """The viewer in a capture on a white background: the columns that are
    mostly white from top to bottom, then the rows mostly white across them.
    (builder_overlay_test.viewerBox looks for the default black background.)"""
    import numpy
    px = numpy.asarray(img.convert("RGB")).astype(int)
    white = px.min(axis=2) > 245
    cols = numpy.where(white.mean(axis=0) > 0.6)[0]
    rows = numpy.where(white[:, cols].mean(axis=1) > 0.5)[0] \
        if len(cols) else []
    if not len(rows) or not len(cols) or cols[-1] - cols[0] < 200:
        return None
    return (int(cols[0]), int(rows[0]), int(cols[-1]) + 1, int(rows[-1]) + 1)


def changed(off, on, background):
    """Viewer pixels that are background-coloured with labels off and
    contrast with it once the labels are on: dark on white, light on black."""
    from PIL import Image
    import numpy
    a, b = Image.open(off), Image.open(on)
    box = whiteViewerBox(a) if background == "white" else bo.viewerBox(a)
    if box is None or a.size != b.size:
        return -1
    pa = numpy.asarray(a.convert("L").crop(box)).astype(int)
    pb = numpy.asarray(b.convert("L").crop(box)).astype(int)
    if background == "white":
        return int(((pa > 200) & (pb < 110)).sum())
    return int(((pa < 50) & (pb > 140)).sum())


def labelSets(text):
    """The ECCE_RESIDUE_LABELS trace lines: (line, [(name, box)])."""
    out = []
    for line in text.splitlines():
        if "ECCE_RESIDUE_LABELS:" not in line:
            continue
        body = line.split("ECCE_RESIDUE_LABELS:", 1)[1]
        labels = [(m.group(1), tuple(float(v) for v in m.group(2, 3, 4, 5)))
                  for m in re.finditer(r"(\S+) *@(-?[\d.]+),(-?[\d.]+),(-?[\d.]+),(-?[\d.]+)", body)]
        if labels:
            out.append(("trace %d" % (len(out) + 1), labels))
    return out


def overlap(a, b):
    """Boxes (x0, y0, x1, y1) share area (touching edges do not count)."""
    return a[0] < b[2] and b[0] < a[2] and a[1] < b[3] and b[1] < a[3]


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", default=os.path.join(REPO, "build-cmake"))
    ap.add_argument("--pdb", default=os.path.join(REPO, "tests", "dock", "fixtures", "1iep.pdb"))
    ap.add_argument("--keep", action="store_true")
    ap.add_argument("--png", help="keep the pictures here")
    ap.add_argument("--prefs", help="a wxbuilder.ini to start the Builder with "
                    "(copied into the isolated profile, never the real one)")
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
        if args.prefs:
            shutil.copy(args.prefs, os.path.join(s.state, ".ECCE", "wxbuilder.ini"))
        display = xdisplay.Display().__enter__()
        env = s.env({"DISPLAY": display.name, "GTK_THEME": "Adwaita",
                     "ECCE_RESIDUE_LABEL_TRACE": "1"})
        text, _shots = bo.runScript(
            s, display, env, wrappers, ["-context", url],
            # "display ..." is the Display panel's scene-script hook (the
            # Builder script has no such command and would skip it), so this
            # runs as an ECCE_VIEWER_SCENE script.
            #
            # No "display background" before the white checks: changing the
            # background repaints every style's labels, which hides the fault.
            # At start-up the background (white by default) is set before the
            # default style is created, and that style's own colour node kept
            # white labels; a style chosen later took the same path.
            [  # As the Builder opens: white background, labels on.
             "display residuelabels off",
             "hold 2", "shot s0",
             "display residuelabels on",
             "hold 3", "shot s1",
             # Another atom style chosen on the white background.
             "display residuelabels off",
             "display style Stick",
             "hold 2", "shot t0",
             "display residuelabels on",
             "hold 3", "shot t1",
             # Cartoon chosen on white, before any background change: a
             # background change repaints every colour node, so only this
             # shows a new style's own node taking the Foreground colour.
             # Cartoon is chosen once: choosing it again crashes the Builder.
             # Labels are switched on before Cartoon exists: the new style
             # must take the setting, as it does when a structure is loaded
             # with the preference on (#1437).
             "display residuelabels on",
             "display style Cartoon",
             "viewall",
             "hold 3", "shot n1",
             "display residuelabels off",
             "hold 2", "shot n0",
             "display residuelabels on",
             "hold 2",
             # Cartoon on black.
             "display residuelabels off",
             "display background 0 0 0",
             "hold 2", "shot kc0",
             "display residuelabels on",
             "hold 3", "shot kc1",
             # Control: Stick on black, so a pass on white cannot come from
             # labels never being drawn.
             "display residuelabels off",
             "display style Stick",
             "viewall",
             "hold 2", "shot k0",
             "display residuelabels on",
             "hold 3", "shot k1"], os.path.join(s.state, "png"), "reslabel",
            scene=True)
        png = os.path.join(s.state, "png")
        failed = [l for l in text.splitlines() if l.startswith("ECCE_VIEWER_SCENE:")]
        check(not failed, "the scene script ran: %s" % "; ".join(failed))
        shots = {n: os.path.join(png, "reslabel-%s.png" % n) for n in ("s0", "s1", "t0", "t1", "n0", "n1",
                                                                "kc0", "kc1", "k0", "k1")}
        if args.png:
            os.makedirs(args.png, exist_ok=True)
            for n, f in shots.items():
                if os.path.exists(f):
                    shutil.copy(f, os.path.join(args.png, "labels-%s.png" % n))
        missing = [n for n, f in shots.items() if not os.path.exists(f)]
        if not check(not missing, "ten pictures were taken; missing: %s" % " ".join(missing)):
            say("\n".join(text.splitlines()[-40:]))
        if all(os.path.exists(f) for f in shots.values()):
            for off, on, what in (("k0", "k1", "control, on black"),
                                  ("kc0", "kc1", "Cartoon on black")):
                n = changed(shots[off], shots[on], "black")
                say("    %s: %d pixels turned light" % (what, n))
                check(n > MINDARK, "%s: residue labels show: %d pixels" % (what, n))
            for off, on, what in (("s0", "s1", "as the Builder opens"),
                                  ("t0", "t1", "after choosing Stick"),
                                  ("n0", "n1", "Cartoon chosen on white")):
                n = changed(shots[off], shots[on], "white")
                say("    %s: %d pixels turned dark" % (what, n))
                check(n > MINDARK, "%s: residue labels are dark on white: %d pixels" % (what, n))
        placed = labelSets(text)
        traces = [l for l in text.splitlines() if "ECCE_RESIDUE_LABELS:" in l]
        say("    %d trace lines, %d with labels; first: %s"
            % (len(traces), len(placed), traces[0][:160] if traces else "-"))
        check(placed, "the residue labels were traced")
        water, clash = [], []
        for what, labels in placed:
            water += [n for n, _ in labels if n.upper() in ("HOH", "WAT", "SOL")]
            boxes = [b for _, b in labels]
            clash += [(what, i, j) for i in range(len(boxes)) for j in range(i)
                      if overlap(boxes[i], boxes[j])]
            say("    %s: %d labels" % (what, len(labels)))
        # 1IEP has ~120 waters: a pass that labels every residue would show some.
        check(not water and any(len(l) for _, l in placed),
              "labels were placed, none on water (%d were)" % len(water))
        check(not clash, "no two labels overlap (%d pairs do)" % len(clash))
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()
    return CHECKS.report()


if __name__ == "__main__":
    sys.exit(main())
