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
    and Undo restores it. Centres = selection follows the selection, also
    through Undo and Redo of a click on empty space.
  * a pyrosilicate fragment H6Si2O7: two corner-sharing tetrahedra, 4 faces
    and 6 edges each.
  * cubic SrTiO3 (CIF, Ti on the cell corner): the Ti octahedron takes O
    from the neighbouring cells and is drawn at all 8 corners of the shown
    cell (Center Lattice off, so the box starts at the origin); Sr with a
    3.0 A cut-off is a cuboctahedron (14 faces); Ti=10 A gives a shell too
    large to draw and nan is refused; after
    Replicate 2x2x2 the 8 Ti give 27 octahedra on the block, 8 once the
    cell is hidden.
  * a skewed, unreduced cell (b = 4a + (0, 2, 0)): one Ti finds its six
    images 2 A away, four cells along a; none once the cell is deleted.

Steps are read with "polyhedra info", which never rebuilds: a refresh the
Builder misses shows as stale geometry.

With --png each case is photographed on white. Exit status 77 (skip)
without Xvfb, import, python3-pil or the built binaries.
"""

import argparse
import math
import os
import re
import shutil
import time
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tests"))
sys.path.insert(0, os.path.join(REPO, "tests", "launch"))

import buildtree  # noqa: E402
import builder_overlay_test as bo  # noqa: E402
import harness  # noqa: E402
from harness import say  # noqa: E402

GUI = ("builder", "organizer")
SRTIO3 = os.path.join(REPO, "tests", "fixtures", "cif", "srtio3.cif")
CASES = ("co", "si", "srtio3", "skewed", "tiny", "contexts", "invert", "nub")
#  A valid but unreduced cell: a = 2 along x, b = (8, 2, 0), c = 2 along z.
#  One Ti; its six nearest images (+-a, +-c, and b - 4a = (0, 2, 0)) are
#  2 A away, four cells along a.
SKEWED = """data_skewed
_cell_length_a 2.0
_cell_length_b %.6f
_cell_length_c 2.0
_cell_angle_alpha 90.0
_cell_angle_beta 90.0
_cell_angle_gamma %.6f
_symmetry_space_group_name_H-M 'P 1'
loop_
_symmetry_equiv_pos_as_xyz
'x,y,z'
loop_
_atom_site_label
_atom_site_type_symbol
_atom_site_fract_x
_atom_site_fract_y
_atom_site_fract_z
Ti1 Ti 0.5 0.5 0.5
""" % (math.sqrt(68.0), math.degrees(math.atan2(2.0, 8.0)))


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


def two_cof6():
    """Two octahedral CoF6 10 A apart: atoms 1-7 and 8-14, 6 bonds each."""
    atoms = []
    for x0 in (0.0, 10.0):
        atoms.append(("Co", (x0, 0.0, 0.0)))
        for u in ([1, 0, 0], [-1, 0, 0], [0, 1, 0], [0, -1, 0], [0, 0, 1], [0, 0, -1]):
            atoms.append(("F", (x0 + 1.9 * u[0], 1.9 * u[1], 1.9 * u[2])))
    return xyz(atoms, "two CoF6")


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


def scene(text, command, k=0):
    """What a render traversal of the k-th `command` reached: (sets,
    vertices, centre, mean) of the attached face sets, or None."""
    hits = [lines for cmd, lines in steps(text) if cmd == command]
    if len(hits) <= k:
        return None
    for line in hits[k]:
        m = re.match(r"polyscene sets=(\d+) vertices=(\d+) centre=(\S+) (\S+) (\S+) "
                     r"mean=(\S+)", line)
        if m:
            return (int(m.group(1)), int(m.group(2)),
                    tuple(float(x) for x in m.group(3, 4, 5)), float(m.group(6)))
    return None


def scene_matches(text):
    """Every report against the geometry actually attached: as many face
    sets as polyhedra drawn, as many vertices as their ligands."""
    bad, seen = [], 0
    for cmd, lines in steps(text):
        count = [re.match(r"polyhedra=(\d+)", l) for l in lines]
        count = [int(m.group(1)) for m in count if m]
        sc = [re.match(r"polyscene sets=(\d+) vertices=(\d+)", l) for l in lines]
        sc = [(int(m.group(1)), int(m.group(2))) for m in sc if m]
        if not count or not sc:
            continue
        seen += 1
        ligands = sum(int(m.group(1)) for m in
                      (re.match(r"polyhedron \d+ \S+ ligands (\d+)", l) for l in lines) if m)
        if sc[0] != (count[0], ligands):
            bad.append("%s: drawn %s, reported %d with %d ligands" % (cmd, sc[0], count[0], ligands))
    return seen, bad


def cif(a, b, c, atoms):
    """A P1 cell with right angles and atoms [(label, element, fx, fy, fz)]."""
    text = SKEWED.split("loop_\n_atom_site_label")[0]
    text = text.replace("data_skewed", "data_cell").replace(
        "_cell_length_a 2.0", "_cell_length_a %g" % a).replace(
        "_cell_length_b %.6f" % math.sqrt(68.0), "_cell_length_b %g" % b).replace(
        "_cell_length_c 2.0", "_cell_length_c %g" % c).replace(
        "_cell_angle_gamma %.6f" % math.degrees(math.atan2(2.0, 8.0)), "_cell_angle_gamma 90.0")
    text += ("loop_\n_atom_site_label\n_atom_site_type_symbol\n_atom_site_fract_x\n"
             "_atom_site_fract_y\n_atom_site_fract_z\n")
    return text + "".join("%s %s %.7g %.7g %.7g\n" % at for at in atoms)


def tiny_cif(a):
    """A one-atom cubic cell of edge a: with Ti=10 every image within the
    cut-off, millions of them, is a ligand."""
    return SKEWED.replace("data_skewed", "data_tiny").replace(
        "_cell_length_a 2.0", "_cell_length_a %g" % a).replace(
        "_cell_length_b %.6f" % math.sqrt(68.0), "_cell_length_b %g" % a).replace(
        "_cell_length_c 2.0", "_cell_length_c %g" % a).replace(
        "_cell_angle_gamma %.6f" % math.degrees(math.atan2(2.0, 8.0)), "_cell_angle_gamma 90.0")


def display_info(text, k=0):
    """The Display panel's "display info" lines (k-th), as a dict."""
    infos = [lines for cmd, lines in steps(text) if cmd == "display info"]
    if k >= len(infos):
        return None
    out = {}
    for l in infos[k]:
        m = re.match(r"display (\S+) ?(.*)", l)
        if m:
            out[m.group(1)] = m.group(2)
    return out


def shot_lines(args, tag):
    if not args.png:
        return []
    return ["background 1 1 1", "rotatex 20", "rotate 25", "viewall",
            "wait 800", "shot " + tag]


def newCalc(s, env, wrappers, name):
    """A new NWChem calculation in project "polyhedra"; its URL."""
    work = os.path.join(s.state, "orgcmd")
    os.makedirs(work, exist_ok=True)
    cmd = os.path.join(work, name + ".cmd")
    open(cmd, "w").close()
    org, log = bo.organizer(s, None, env, wrappers, cmd, name)
    try:
        bo.orgCommand(cmd, log, "newproject polyhedra")
        out = bo.orgCommand(cmd, log, "newcalc polyhedra %s NWChem" % name)
    finally:
        bo.stop(org)
    return out.split()[1] if out.startswith("ok ") else ""


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    buildtree.add_argument(ap)
    ap.add_argument("--png")
    ap.add_argument("--keep", action="store_true")
    ap.add_argument("--case", choices=CASES, action="append",
                    help="run only this structure (repeatable); default all")
    args = ap.parse_args()
    build = buildtree.find(args.build)
    for tool in ("Xvfb", "import"):
        if not shutil.which(tool, path=os.environ.get("PATH", "") + os.pathsep + "/usr/sbin"):
            harness.skip("%s is not installed" % tool)
    try:
        from PIL import Image  # noqa: F401
    except ImportError:
        harness.skip("python3-pil is needed")
    harness.prerequisites(build, ())
    for exe in GUI:
        if not os.access(buildtree.exe(os.path.join(build, exe)), os.X_OK):
            buildtree.missing("%s is not built in %s" % (exe, build))
    import xdisplay

    cases = args.case or CASES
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
    skewed = os.path.join(files, "skewed.cif")
    with open(skewed, "w") as handle:
        handle.write(SKEWED)

    display = None
    extra = {"ECCE_PANEL_MODE": "detail", "ECCE_TEST_XYZ_UNITS": "angstrom"}
    if args.png:
        #  Under Xvfb (llvmpipe) peeling is slow and would fall back; the
        #  pictures are meant to show the blended faces as on hardware.
        extra.update({"ECCE_GL_PATH": "hardware", "ECCE_TRANSPARENCY_FALLBACK_MS": "0"})
    try:
        if not s.services(True):
            bo.check(False, "services came up")
            return 1
        xdisplay.SCREEN = "1366x768x24"
        display = xdisplay.Display().__enter__()
        env = s.env({"DISPLAY": display.name, "GTK_THEME": "Adwaita",
                     "PATH": wrappers + os.pathsep + s.env()["PATH"]})

        def run(name, lines, argv=()):
            text, _ = bo.runScript(s, display, env, wrappers, list(argv), lines, png,
                                   "polyhedra-" + name, extra)
            fails = [l for l in text.splitlines()
                     if "ECCE_BUILDER_SCRIPT" in l and "=nan" not in l and "=abc" not in l and
                     "select 1 999" not in l and "select 0 x" not in l and
                     "style Nope" not in l and
                     ("FAIL" in l or "missing or disabled" in l or "no lattice" in l)]
            bo.check(not fails, "%s: every script line ran %s" % (name, fails))
            seen, bad = scene_matches(text)
            bo.check(seen > 0 and not bad,
                     "%s: the scene holds what is reported (%d steps) %s" % (name, seen, bad))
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
                        "emptyclick", "wait 300", "polyhedra info",
                        "undo", "wait 300", "polyhedra info",
                        "redo", "wait 300", "polyhedra info",
                        "polyhedra cutoffs Co=abc", "display info",
                        "polyhedra cutoffs Co=2.5", "display info",
                        "polyhedra cutoffs Co=abc", "polyhedra on",
                        "display reset", "wait 300", "polyhedra info", "display info",
                        # Render > Style > Coordination Polyhedra toggles them
                        "menu Render|Coordination Polyhedra", "wait 300", "polyhedra info",
                        "menu Render|Coordination Polyhedra", "wait 300", "polyhedra info",
                        "quit"])
            on, moved, back = (poly(text, "polyhedra on"), poly(text, "polyhedra info"),
                               poly(text, "polyhedra info", 1))
            none_sel, co_sel = poly(text, "polyhedra info", 2), poly(text, "polyhedra info", 3)
            cleared, undone, redone, off = (poly(text, "polyhedra info", k) for k in (4, 5, 6, 7))
            if bo.check(None not in (on, moved, back, none_sel, co_sel, cleared, undone,
                                     redone, off),
                        "co: every step reported"):
                bo.check(on[0] == (1, 8, 12), "co: one octahedron, %s" % (on[0],))
                bo.check(len(on[1]) == 1 and on[1][0][:3] == (1, "Co", 6) and
                         abs(on[1][0][6] - 1.97) < 0.01,
                         "co: centre Co with its 6 N at 1.97 A, not the H: %s" % on[1])
                mean = moved[1][0][6] if moved[1] else 0
                bo.check(moved[0] == (1, 8, 12) and abs(mean - (5 * 1.97 + 2.37) / 6) < 0.005,
                         "co: moving an N moves the polyhedron (mean %.3f)" % mean)
                drawn = [scene(text, "polyhedra on"), scene(text, "polyhedra info"),
                         scene(text, "polyhedra info", 1)]
                bo.check(None not in drawn and
                         abs(drawn[0][3] - 1.97) < 0.01 and
                         abs(drawn[1][3] - (5 * 1.97 + 2.37) / 6) < 0.005 and
                         abs(drawn[2][3] - 1.97) < 0.01 and
                         max(abs(x) for x in drawn[0][2]) < 0.01,
                         "co: the drawn octahedron sits on Co and its vertices move "
                         "and come back: %s" % (drawn,))
                mean = back[1][0][6] if back[1] else 0
                bo.check(abs(mean - 1.97) < 0.01, "co: Undo restores it (mean %.3f)" % mean)
                bo.check(none_sel[0] == (0, 0, 0),
                         "co: centres=selection, nothing selected: %s" % (none_sel[0],))
                bo.check(co_sel[0] == (1, 8, 12),
                         "co: centres=selection, Co selected: %s" % (co_sel[0],))
                bo.check(cleared[0] == (0, 0, 0),
                         "co: a click on empty space clears it: %s" % (cleared[0],))
                bo.check(undone[0] == (1, 8, 12),
                         "co: Undo of that click brings it back: %s" % (undone[0],))
                bo.check(redone[0] == (0, 0, 0), "co: Redo clears it again: %s" % (redone[0],))
                bo.check(off[0] == (0, 0, 0), "co: Reset turns them off: %s" % (off[0],))
            menuOn, menuOff = poly(text, "polyhedra info", 8), poly(text, "polyhedra info", 9)
            if bo.check(None not in (menuOn, menuOff), "co: the Style menu steps reported"):
                bo.check(menuOn[0] == (1, 8, 12),
                         "co: Render > Style > Coordination Polyhedra draws them: %s"
                         % (menuOn[0],))
                bo.check(menuOff[0] == (0, 0, 0),
                         "co: choosing it again removes them: %s" % (menuOff[0],))
            bad, good, reset = (display_info(text, k) for k in range(3))
            if bo.check(None not in (bad, good, reset), "co: the panel reported three times"):
                bo.check(bad.get("polyfield") == "Co=abc" and bad.get("polyfieldred") == "1",
                         "co: an unreadable cut-off stays in the field, red: %s"
                         % ((bad.get("polyfield"), bad.get("polyfieldred")),))
                bo.check(good.get("polyfield") == "Co=2.5" and good.get("polyfieldred") == "0"
                         and good.get("polycutoffs") == "Co=2.5",
                         "co: a readable one is used and the red goes: %s"
                         % ((good.get("polyfield"), good.get("polyfieldred")),))
                bo.check(reset.get("polyhedra") == "0" and reset.get("polyfield") == "" and
                         reset.get("polyfieldred") == "0",
                         "co: Reset clears the field and the red: %s" % (reset,))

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
                        "polyhedra info",
                        "polyhedra centres Ti", "polyhedra cutoffs Ti=10", "wait 300",
                        "polyhedra info", "polyhedra cutoffs Ti=nan"]
                       + (["polyhedra centres Ti Sr", "polyhedra cutoffs Sr=3.0", "wait 300"]
                          + shot_lines(args, "srtio3-tisr")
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
            big, hidden = poly(text, "polyhedra info", 2), poly(text, "polyhedra info", 3)
            m = re.search(r"polyhedra cutoffs Ti=nan: (.*)", text)
            bo.check(m is not None and "FAIL" in m.group(1),
                     "srtio3: a cut-off of nan is refused: %s" % (m.group(1) if m else None))
            info = [lines for cmd, lines in steps(text) if cmd == "polyhedra info"]
            over = [int(x) for l in (info[2] if len(info) > 2 else [])
                    for x in re.findall(r"oversized=(\d+)", l)]
            bo.check(big is not None and big[0] == (0, 0, 0) and over == [1],
                     "srtio3: Ti=10 A is no polyhedron, one shell over 24 ligands: %s %s"
                     % (big[0] if big else None, over))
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

        if "skewed" in cases:
            text = run("skewed", ["wait 3000", "import " + skewed, "wait 2500", "info",
                                  "polyhedra centres Ti", "polyhedra cutoffs Ti=2.5",
                                  "polyhedra on", "wait 500", "polyhedra info",
                                  "panel Periodic Builder", "wait 1500",
                                  "pbc delete", "wait 1000", "polyhedra info",
                                  "polyhedra off", "quit"])
            got, deleted = poly(text, "polyhedra info"), poly(text, "polyhedra info", 1)
            bo.check(got is not None and got[0] == (1, 8, 12) and got[1] and
                     got[1][0][2] == 6 and abs(got[1][0][6] - 2.0) < 0.01,
                     "skewed cell: Ti among its six images 2 A away, an octahedron: %s"
                     % (got,))
            bo.check(deleted is not None and deleted[0] == (0, 0, 0),
                     "skewed: Delete of the cell takes the periodic polyhedron away: %s"
                     % (deleted,))

        if "tiny" in cases:
            tiny = os.path.join(files, "tiny.cif")
            with open(tiny, "w") as handle:
                handle.write(tiny_cif(0.02))
            began = time.time()
            text = run("tiny", ["wait 3000", "import " + tiny, "wait 2500",
                                "polyhedra centres Ti", "polyhedra cutoffs Ti=10",
                                "polyhedra on", "wait 300", "polyhedra info",
                                "polyhedra off", "quit"])
            took = time.time() - began
            got = poly(text, "polyhedra info")
            over = [int(x) for x in re.findall(r"oversized=(\d+)", text)]
            bo.check(got is not None and got[0] == (0, 0, 0) and 1 in over and took < 120,
                     "tiny: a 0.02 A cell with Ti=10 is one oversized shell, found at "
                     "once (%s, oversized %s, %.0f s)" % (got and got[0], over, took))
            # A needle cell (0.001 x 0.001 x 30 A) with an O half the long
            # axis away, listed first: no shift along c brings it within
            # 10 A, so it must cost nothing, not 20001^2 x 3 positions.
            needle = os.path.join(files, "needle.cif")
            with open(needle, "w") as handle:
                handle.write(cif(0.001, 0.001, 30.0, [("O1", "O", 0.5, 0.5, 0.0),
                                                      ("Ti1", "Ti", 0.5, 0.5, 0.5)]))
            # And a 40 A needle with an O exactly 10 A along c and half a
            # cell off on both short axes: every one of its images is just
            # outside the sphere, however many the short axes allow (4e8
            # with a bound per axis).
            for name, c, atoms in (
                    ("needle", 30.0, [("O1", "O", 0.0, 0.0, 0.0), ("Ti1", "Ti", 0.5, 0.5, 0.5)]),
                    ("grazing", 40.0, [("O1", "O", 0.5, 0.5, 0.25), ("Ti1", "Ti", 0.0, 0.0, 0.0)])):
                path = os.path.join(files, name + ".cif")
                with open(path, "w") as handle:
                    handle.write(cif(0.001, 0.001, c, atoms))
                text = run(name, ["wait 3000", "import " + path, "wait 2500",
                                  "polyhedra centres Ti", "polyhedra cutoffs Ti=10",
                                  "polyhedra on", "wait 300", "polyhedra info",
                                  "polyhedra off", "quit"])
                info = [lines for cmd, lines in steps(text) if cmd == "polyhedra info"]
                m = re.search(r"oversized=(\d+) searched=(\d+)",
                              "\n".join(info[0]) if info else "")
                bo.check(m is not None and m.group(1) == "1" and int(m.group(2)) < 10000,
                         "%s: Ti=10 oversized, the O out of reach costs little "
                         "(positions searched: %s)" % (name, m.group(2) if m else None))

        if "invert" in cases:
            cof = os.path.join(files, "two_cof6.xyz")
            with open(cof, "w") as handle:
                handle.write(two_cof6())
            text = run("invert", ["wait 3000", "import " + cof, "wait 1500",
                                  "polyhedra centres selection", "polyhedra on",
                                  "select 1 2 3 4 5 6 7", "selectbonds", "wait 300",
                                  "polyhedra info", "menu Edit|Invert Selection", "wait 300",
                                  "polyhedra info", "select 1 999", "select 0 x",
                                  "polyhedra off", "quit"])
            before, after = poly(text, "polyhedra info"), poly(text, "polyhedra info", 1)
            bad = re.findall(r"ECCE_BUILDER_SCRIPT: select (?:1 999|0 x): (.*)", text)
            bo.check(bad == ["FAIL: select: no atom 999", "FAIL: select: no atom x"],
                     "invert: select names the bad atom: %s" % (bad,))
            bo.check(before is not None and [x[0] for x in before[1]] == [1],
                     "invert: one unit selected, its Co (1) is the centre: %s" % (before,))
            bo.check(after is not None and [x[0] for x in after[1]] == [8],
                     "invert: Invert Selection (same atom and bond counts) moves it to "
                     "the other Co (8): %s" % (after,))
            at = [scene(text, "polyhedra info", k) for k in (0, 1)]
            bo.check(None not in at and abs(at[1][2][0] - at[0][2][0] - 10.0) < 0.01,
                     "invert: the drawn octahedron moves 10 A, to the other Co: %s" % (at,))

        if "nub" in cases:
            # A bare Si from the Builder has four Nubs (open valences), not
            # ligands; the same Si with four O has a tetrahedron. The first
            # line also checks that "display style" works before the
            # Display panel has ever been shown.
            sio4 = os.path.join(files, "sio4.xyz")
            with open(sio4, "w") as handle:
                handle.write(xyz([("Si", (0, 0, 0))] +
                                 [("O", tuple(1.63 / math.sqrt(3) * x for x in v))
                                  for v in ((1, 1, 1), (1, -1, -1), (-1, 1, -1), (-1, -1, 1))],
                                 "SiO4"))
            text = run("nub", ["wait 3000", "display style CPK", "display info",
                               "display style Nope",
                               "add Si Tetrahedral 0 0 0", "wait 500", "info",
                               "polyhedra centres Si Nub", "polyhedra on", "wait 300",
                               "polyhedra info", "import " + sio4, "wait 1500",
                               "polyhedra info", "polyhedra off", "quit"])
            first = display_info(text)
            bo.check(first is not None and first.get("style") == "CPK",
                     "nub: display style CPK in a fresh Builder applies: %s"
                     % (first and first.get("style"),))
            m = re.search(r"ECCE_BUILDER_SCRIPT: display style Nope: (.*)", text)
            bo.check(m is not None and m.group(1).startswith("FAIL"),
                     "nub: an unknown style is a FAIL: %s" % (m and m.group(1),))
            m = re.search(r"BUILDER: atoms=(\d+) lattice=\S+ nubs=(\d+)", text)
            bare, real = poly(text, "polyhedra info"), poly(text, "polyhedra info", 1)
            bo.check(m is not None and m.group(2) == "4" and bare is not None and
                     bare[0] == (0, 0, 0),
                     "nub: Si with four Nubs draws nothing: %s %s"
                     % (m and m.groups(), bare and bare[0]))
            bo.check(real is not None and real[0] == (1, 4, 6) and real[1] and
                     real[1][-1][2] == 4,
                     "nub: Si with four O draws a tetrahedron: %s" % (real,))

        if "contexts" in cases:
            first, other = (newCalc(s, env, wrappers, name) for name in ("first", "other"))
            if bo.check(first and other, "contexts: two calculations made"):
                text = run(
                    "contexts",
                    ["wait 3000", "import " + co, "wait 1500", "polyhedra centres TM",
                     "context " + other, "wait 2000", "import " + co, "wait 1500",
                     "polyhedra on", "wait 300", "polyhedra info",
                     "context " + first, "wait 2000", "polyhedra info",
                     "polyhedra off", "context " + other, "wait 2000", "polyhedra info",
                     "quit"], ["-context", first])
                on_other, back_first, off_other = (poly(text, "polyhedra info", k)
                                                   for k in range(3))
                bo.check(on_other is not None and on_other[0] == (1, 8, 12),
                         "contexts: on in the second calculation: %s" % (on_other,))
                bo.check(back_first is not None and back_first[0] == (1, 8, 12),
                         "contexts: switched back, the first one has it too: %s"
                         % (back_first,))
                bo.check(off_other is not None and off_other[0] == (0, 0, 0),
                         "contexts: off in the first, gone in the second: %s" % (off_other,))

    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()
    say("FAILED: " + "; ".join(bo.failures) if bo.failures else "PASSED")
    return 1 if bo.failures else 0


if __name__ == "__main__":
    sys.exit(main())
