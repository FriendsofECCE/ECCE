#!/usr/bin/env python3
"""Coordination polyhedra in the Builder's viewer (#1432).

    tests/apps/polyhedra_test.py [--build build-cmake] [--png DIR] [--keep]
                                 [--case co|si|srtio3 ...]

Three structures are imported with File > Import and the polyhedra switched
on through the Display panel's own controls (Builder script "polyhedra",
which reports what is drawn):

  * [Co(NH3)6]3+ (XYZ, bonds from the import): one octahedron, 8 faces and
    12 edges around Co; the centre's bonded N, not the H within reach.
    Moving one N (Translate, selected atoms) changes the drawn polyhedron,
    and Undo restores it. Centres = selection follows the selection.
  * a pyrosilicate fragment H6Si2O7: two corner-sharing tetrahedra, 4 faces
    and 6 edges each.
  * cubic SrTiO3 (CIF, Ti on the cell corner): the Ti octahedron takes O
    from the neighbouring cells and is drawn at all 8 corners of the shown
    cell (Center Lattice off, so the box starts at the origin); Sr with a
    3.0 A cut-off is a cuboctahedron (14 faces); after
    Replicate 2x2x2 the 8 Ti give 27 octahedra on the block, and 8 once
    the cell is hidden.

With --png each case is photographed on white. Exit status 77 (skip)
without Xvfb, import, python3-pil or the built binaries.
"""

import argparse
import math
import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tests", "launch"))

import builder_overlay_test as bo  # noqa: E402
import harness  # noqa: E402
from harness import say  # noqa: E402

GUI = ("builder",)
SRTIO3 = os.path.join(REPO, "tests", "fixtures", "cif", "srtio3.cif")


def unit(v):
    n = math.sqrt(sum(x * x for x in v))
    return [x / n for x in v]


def cross(a, b):
    return [a[1]*b[2] - a[2]*b[1], a[2]*b[0] - a[0]*b[2], a[0]*b[1] - a[1]*b[0]]


def around(u, angle, phases):
    """Directions at `angle` degrees from u, at the given azimuths."""
    p = unit(cross(u, [0.0, 0.0, 1.0] if abs(u[2]) < 0.9 else [1.0, 0.0, 0.0]))
    q = cross(u, p)
    c, s = math.cos(math.radians(angle)), math.sin(math.radians(angle))
    return [[c*u[k] + s*(math.cos(math.radians(f))*p[k] + math.sin(math.radians(f))*q[k])
             for k in range(3)] for f in phases]


def xyz(atoms, title):
    return "%d\n%s\n" % (len(atoms), title) + "".join(
        "%s %.4f %.4f %.4f\n" % (e, x, y, z) for e, (x, y, z) in atoms)


def cobalt_hexammine():
    """Co-N 1.97, N-H 1.01, Co-N-H 111 deg."""
    atoms = [("Co", (0.0, 0.0, 0.0))]
    for u in ([1, 0, 0], [-1, 0, 0], [0, 1, 0], [0, -1, 0], [0, 0, 1], [0, 0, -1]):
        n = [1.97 * x for x in u]
        atoms.append(("N", n))
        for d in around([float(x) for x in u], 180 - 111, (0, 120, 240)):
            atoms.append(("H", [n[k] + 1.01 * d[k] for k in range(3)]))
    # N first, then its hydrogens: N atoms are 2, 6, 10, ... (1-based)
    return xyz(atoms, "hexaamminecobalt(III)")


def pyrosilicate():
    """H6Si2O7: Si-O 1.62, Si-O-Si 145 deg, O-H 0.96."""
    half = math.radians(145 / 2)
    atoms = [("O", (0.0, 0.0, 0.0))]
    for side, phase in ((-1, 0), (1, 60)):
        si = [side * 1.62 * math.sin(half), -1.62 * math.cos(half), 0.0]
        atoms.append(("Si", si))
        u = unit([-x for x in si])
        for d in around(u, 109.47, (phase, phase + 120, phase + 240)):
            o = [si[k] + 1.62 * d[k] for k in range(3)]
            atoms.append(("O", o))
            atoms.append(("H", [o[k] + 0.96 * d[k] for k in range(3)]))
    return xyz(atoms, "pyrosilicic acid")


def steps(text):
    """[(script line, its BUILDER lines)], in order: the Builder prints a
    line's output before "ECCE_BUILDER_SCRIPT: <line>: <outcome>"."""
    out, buf = [], []
    for line in text.splitlines():
        m = re.search(r"ECCE_BUILDER_SCRIPT: (.*): (\S.*)$", line)
        if m:
            out.append((m.group(1).strip(), buf))
            buf = []
        elif "BUILDER: " in line:
            buf.append(line.split("BUILDER: ", 1)[1])
    return out


def poly(text, command, k=0):
    """What the k-th run of `command` reported: ((count, faces, edges),
    [(centre, element, ligands, faces, edges, image, mean)]), or None."""
    hits = [lines for cmd, lines in steps(text) if cmd == command]
    if len(hits) <= k:
        return None
    count, per = None, []
    for line in hits[k]:
        m = re.match(r"polyhedra=(\d+) faces=(\d+) edges=(\d+)", line)
        if m:
            count = tuple(int(x) for x in m.groups())
        m = re.match(r"polyhedron (\d+) (\S+) ligands (\d+) faces (\d+) "
                     r"edges (\d+) image (\d) mean (\S+)", line)
        if m:
            per.append((int(m.group(1)), m.group(2), int(m.group(3)), int(m.group(4)),
                        int(m.group(5)), int(m.group(6)), float(m.group(7))))
    return count, per


def shot_lines(args, tag):
    if not args.png:
        return []
    return ["background 1 1 1", "rotatex 20", "rotate 25", "viewall",
            "wait 800", "shot " + tag]


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", default=os.path.join(REPO, "build-cmake"))
    ap.add_argument("--png")
    ap.add_argument("--keep", action="store_true")
    ap.add_argument("--case", choices=("co", "si", "srtio3"), action="append",
                    help="run only this structure (repeatable); default all")
    args = ap.parse_args()
    build = os.path.abspath(args.build)
    for tool in ("Xvfb", "import"):
        if not shutil.which(tool, path=os.environ.get("PATH", "") + os.pathsep + "/usr/sbin"):
            harness.skip("%s is not installed" % tool)
    try:
        from PIL import Image  # noqa: F401
    except ImportError:
        harness.skip("python3-pil is needed")
    harness.prerequisites(build, ())
    for exe in GUI:
        if not os.access(os.path.join(build, exe), os.X_OK):
            harness.skip("%s is not built in %s" % (exe, build))
    import xdisplay

    cases = args.case or ("co", "si", "srtio3")
    s = harness.Session(build, "polyhedra-" + "-".join(cases), {}, local=True,
                        keep=args.keep)
    png = args.png or os.path.join(s.state, "png")
    os.makedirs(png, exist_ok=True)
    for exe in GUI:
        harness.link(os.path.join(build, exe), os.path.join(s.home, "bin", exe))
    wrappers = os.path.join(s.state, "wrappers")
    shutil.rmtree(wrappers, ignore_errors=True)
    shutil.copytree(os.path.join(build, "wrappers"), wrappers)
    for entry in os.listdir(wrappers):
        os.chmod(os.path.join(wrappers, entry), 0o755)
    files = os.path.join(s.state, "structures")
    os.makedirs(files, exist_ok=True)
    co = os.path.join(files, "co_nh3_6.xyz")
    si = os.path.join(files, "h6si2o7.xyz")
    with open(co, "w") as handle:
        handle.write(cobalt_hexammine())
    with open(si, "w") as handle:
        handle.write(pyrosilicate())

    display = None
    extra = {"ECCE_PANEL_MODE": "detail", "ECCE_TEST_XYZ_UNITS": "angstrom"}
    try:
        if not s.services(True):
            bo.check(False, "services came up")
            return 1
        xdisplay.SCREEN = "1366x768x24"
        display = xdisplay.Display().__enter__()
        env = s.env({"DISPLAY": display.name, "GTK_THEME": "Adwaita",
                     "PATH": wrappers + os.pathsep + s.env()["PATH"]})

        def run(name, lines):
            text, _ = bo.runScript(s, display, env, wrappers, [], lines, png,
                                   "polyhedra-" + name, extra)
            fails = [l for l in text.splitlines()
                     if "ECCE_BUILDER_SCRIPT" in l and "FAIL" in l]
            bo.check(not fails, "%s: every script line ran %s" % (name, fails))
            return text

        # [Co(NH3)6]3+
        if "co" in cases:
            text = run("co", ["wait 3000", "import " + co, "wait 1500",
                              "polyhedra centres TM", "polyhedra on", "wait 500"]
                       + shot_lines(args, "co") +
                       ["select 2", "translate 0.4 0 0 selected", "wait 500", "polyhedra info",
                        "undo", "wait 500", "polyhedra info",
                        "polyhedra centres selection", "select 0", "wait 300", "polyhedra info",
                        "select 1", "wait 300", "polyhedra info",
                        "polyhedra off", "polyhedra info", "quit"])
            on, moved, back = (poly(text, "polyhedra on"), poly(text, "polyhedra info"),
                               poly(text, "polyhedra info", 1))
            none_sel, co_sel, off = (poly(text, "polyhedra info", 2),
                                     poly(text, "polyhedra info", 3), poly(text, "polyhedra info", 4))
            if bo.check(None not in (on, moved, back, none_sel, co_sel, off),
                        "co: every step reported"):
                bo.check(on[0] == (1, 8, 12), "co: one octahedron, %s" % (on[0],))
                bo.check(len(on[1]) == 1 and on[1][0][:3] == (1, "Co", 6) and
                         abs(on[1][0][6] - 1.97) < 0.01,
                         "co: centre Co with its 6 N at 1.97 A, not the H: %s" % on[1])
                mean = moved[1][0][6] if moved[1] else 0
                bo.check(moved[0] == (1, 8, 12) and abs(mean - (5 * 1.97 + 2.37) / 6) < 0.005,
                         "co: moving an N moves the polyhedron (mean %.3f)" % mean)
                mean = back[1][0][6] if back[1] else 0
                bo.check(abs(mean - 1.97) < 0.01, "co: Undo restores it (mean %.3f)" % mean)
                bo.check(none_sel[0] == (0, 0, 0),
                         "co: centres=selection, nothing selected: %s" % (none_sel[0],))
                bo.check(co_sel[0] == (1, 8, 12),
                         "co: centres=selection, Co selected: %s" % (co_sel[0],))
                bo.check(off[0] == (0, 0, 0), "co: off draws none: %s" % (off[0],))

        # Pyrosilicate: two corner-sharing tetrahedra.
        if "si" in cases:
            text = run("si", ["wait 3000", "import " + si, "wait 1500",
                              "polyhedra centres Si", "polyhedra on", "wait 500"]
                       + shot_lines(args, "si") + ["polyhedra info", "polyhedra off", "quit"])
            got = poly(text, "polyhedra info")
            if bo.check(got is not None, "si: polyhedra reported"):
                bo.check(got[0] == (2, 8, 12), "si: two tetrahedra, %s" % (got[0],))
                bo.check(len(got[1]) == 2 and
                         all(x[1] == "Si" and x[2] == 4 and x[3] == 4 for x in got[1]),
                         "si: each Si with 4 O and 4 faces: %s" % got[1])

        # SrTiO3, Ti on the cell corner.
        if "srtio3" in cases:
            text = run("srtio3", ["wait 3000", "import " + SRTIO3, "wait 2500",
                                  # the box from the origin, so Ti sits on its corners
                                  "pbc center off", "pbc showlattice on", "wait 500", "info",
                                  "polyhedra cutoffs", "polyhedra centres Ti",
                                  "polyhedra on", "wait 500"]
                       + shot_lines(args, "srtio3") +
                       ["polyhedra info",
                        "polyhedra centres Sr", "polyhedra cutoffs Sr=3.0", "wait 300",
                        "polyhedra info"]
                       + (["polyhedra centres Ti Sr", "wait 300"] + shot_lines(args, "srtio3-tisr")
                          if args.png else []) +
                       ["polyhedra centres Ti", "polyhedra cutoffs",
                        "pbc replicate 2 2 2", "wait 2000", "info"]
                       + shot_lines(args, "srtio3-222") +
                       ["pbc showlattice off", "wait 500", "polyhedra info",
                        "polyhedra off", "quit"])
            m = re.search(r"BUILDER: atoms=(\d+) lattice=(\S+)", text)
            bo.check(m is not None and m.group(1) == "5" and m.group(2) == "yes",
                     "srtio3: 5 atoms and a lattice: %s" % (m.groups() if m else None,))
            m = re.search(r"BUILDER: cell_images=(\d+)", text)
            bo.check(m is not None and int(m.group(1)) > 0,
                     "srtio3: the cell is shown with its boundary atoms: %s"
                     % (m.group(1) if m else None))
            ti, sr, rep = (poly(text, "polyhedra info"), poly(text, "polyhedra info", 1),
                           poly(text, "info", 1))
            hidden = poly(text, "polyhedra info", 2)
            if bo.check(None not in (ti, sr, rep, hidden), "srtio3: every step reported"):
                per = [x for x in ti[1] if x[1] == "Ti"]
                bo.check(ti[0] == (8, 64, 96) and len(per) == 8 and
                         sum(x[5] for x in per) == 7 and all(x[2] == 6 for x in per),
                         "srtio3: the corner Ti octahedron (6 O, 3 from images) at "
                         "8 corners: %s %s" % (ti[0], per))
                bo.check(per and abs(per[0][6] - 3.905 / 2) < 0.01,
                         "srtio3: Ti-O %.3f A" % (per[0][6] if per else 0))
                bo.check(sr[0] == (1, 14, 24) and sr[1] and sr[1][0][2] == 12,
                         "srtio3: Sr with a 3.0 A cut-off, a cuboctahedron of 12 O: %s %s"
                         % (sr[0], sr[1]))
                bo.check(rep[0] == (27, 216, 324),
                         "srtio3 replicated 2x2x2: 27 octahedra on the block, %s" % (rep[0],))
                bo.check(hidden[0] == (8, 64, 96),
                         "srtio3 2x2x2, cell hidden: the 8 real Ti only, %s" % (hidden[0],))

    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()
    say("FAILED: " + "; ".join(bo.failures) if bo.failures else "PASSED")
    return 1 if bo.failures else 0


if __name__ == "__main__":
    sys.exit(main())
