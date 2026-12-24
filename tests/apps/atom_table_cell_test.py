#!/usr/bin/env python3
"""Atom Table of a structure with a cell, and the scene script's selection.

    tests/apps/atom_table_cell_test.py [--build DIR] [--keep]

Headless on a CIF of a 10 Angstrom cube (written by the test) with a
sodium of occupancy 0 at x = 1 and a chlorine of occupancy 1.

  - the Occ. column shows 0 and 1;
  - x/a set to 0.5 makes x 5, y set to 2 makes y/b 0.2, without a refill;
  - scene script: "select 1", "measure 1 2", "opacity 50 selection" goes
    through: a measured distance leaves the selected atoms selected.

Exit status 77 (skip) without Xvfb or the built Builder.
"""
import argparse
import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tests", "launch"))

import builder_edit_bugs_test as eb  # noqa: E402
import builder_overlay_test as bo  # noqa: E402
import harness  # noqa: E402
from harness import say  # noqa: E402

check = eb.check
# A CIF: the Builder leaves the cell of a PDB out on purpose (#968).
CIF = """\
data_cube
_cell_length_a 10.0
_cell_length_b 10.0
_cell_length_c 10.0
_cell_angle_alpha 90
_cell_angle_beta 90
_cell_angle_gamma 90
_symmetry_space_group_name_H-M 'P 1'
_symmetry_Int_Tables_number 1
loop_
_atom_site_label
_atom_site_type_symbol
_atom_site_fract_x
_atom_site_fract_y
_atom_site_fract_z
_atom_site_occupancy
Na1 Na 0.1 0.1 0.1 0.0
Cl1 Cl 0.4 0.1 0.1 1.0
"""


def tables(text):
    """The printed tables, each a list of rows, each a list of cells."""
    out = []
    for number, row in re.findall(r"BUILDER: tablerow (\d+) (.*)", text):
        if number == "0":
            out.append([])
        out[-1].append(row.split("|"))
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", default=os.path.join(REPO, "build-cmake"))
    ap.add_argument("--keep", action="store_true")
    args = ap.parse_args()
    build = os.path.abspath(args.build)
    if not shutil.which("Xvfb"):
        harness.skip("Xvfb is not installed")
    harness.prerequisites(build, ())
    if not os.access(os.path.join(build, "builder"), os.X_OK):
        harness.skip("builder is not built in %s" % build)
    import xdisplay
    s = harness.Session(build, "atomtablecell", {}, local=True, keep=args.keep)
    for exe in bo.GUI:
        harness.link(os.path.join(build, exe), os.path.join(s.home, "bin", exe))
    wrappers = os.path.join(s.state, "wrappers")
    shutil.rmtree(wrappers, ignore_errors=True)
    shutil.copytree(os.path.join(build, "wrappers"), wrappers)
    for entry in os.listdir(wrappers):
        os.chmod(os.path.join(wrappers, entry), 0o755)
    display = None
    try:
        if not s.services(True):
            check(False, "services came up")
            return 1
        xdisplay.SCREEN = "1366x768x24"
        display = xdisplay.Display().__enter__()
        env = s.env({"DISPLAY": display.name, "GTK_THEME": "Adwaita",
                     "PATH": wrappers + os.pathsep + s.env()["PATH"]})
        cif = os.path.join(s.state, "cube.cif")
        with open(cif, "w") as f:
            f.write(CIF)
        lines = ["wait 3000", "panel Atom Table", "wait 1500", "atomtable",
                 "atomtable set 0 x/a 0.5", "wait 500", "atomtable",
                 "atomtable set 0 Y 2", "wait 500", "atomtable",
                 "shot table", "quit"]
        text = eb.runBuilder(s, env, wrappers, "table", lines, structure=cif)
        seen = tables(text)
        if not check(len(seen) == 3 and all(len(t) == 2 for t in seen),
                     "three tables of two atoms (%s)" % [len(t) for t in seen]):
            say("\n".join("      | " + l for l in text.splitlines()[-30:]))
            return 1
        rows = [t[0] for t in seen]
        say("      " + " / ".join("|".join(r) for r in rows + [seen[0][1]]))
        numbers = [[float(c) for c in r if re.fullmatch(r"-?\d+\.\d{6}", c)]
                   for r in rows]
        check(all(len(n) == 6 for n in numbers), "x y z and x/a y/b z/c")
        for n, want, what in ((numbers[0], (1, 1, 1), "as read"),
                              (numbers[1], (5, 1, 1), "after x/a = 0.5"),
                              (numbers[2], (5, 2, 1), "after y = 2")):
            check(sorted(n) == sorted(list(map(float, want)) + [v / 10 for v in want]),
                  "%s: %s and a tenth of it (%s)" % (what, want, n))
        check("0" in seen[0][0] and "0" not in seen[0][1],
              "occupancy 0 is shown for the atom that has it")

        # Not the run's own folder: runBuilder empties that one.
        out = os.path.join(s.state, "sceneout")
        os.makedirs(out, exist_ok=True)
        scene = os.path.join(out, "scene")
        with open(scene, "w") as f:
            f.write("select 1\nmeasure 1 2\nopacity 50 selection\n"
                    "dsstyle info styles\n")
        text = eb.runBuilder(
            s, env, wrappers, "scene",
            ["wait 60000", "shot never", "quit"], structure=cif,
            extra={"ECCE_VIEWER_SCENE": scene, "ECCE_VIEWER_SCENE_OUT": out})
        failed = os.path.join(out, "FAILED")
        why = open(failed).read().strip() if os.path.exists(failed) else ""
        check(not why and os.path.exists(os.path.join(out, "styles.txt")),
              "after a measurement the selection is still there (%s)" % why)
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()
    say("FAILED: " + "; ".join(eb.failures) if eb.failures else "PASSED")
    return 1 if eb.failures else 0


if __name__ == "__main__":
    sys.exit(main())
