#!/usr/bin/env python3
"""Surface of part of the structure (#1555): Surfaces > "Surface of".

- A protein with its ligand (the stored docking example): "the protein" takes
  the amino acid residues only, never the ligand; "the selected atoms" with the
  ligand selected gives the area and volume of the ligand alone (a calculation
  holding only those atoms); the selection is kept through a move of every atom
  with the selection cleared (as a frame change) and a later click, and "Use
  selection" takes the new one.
- A host with a guest inside it: "all but the selected atoms" with the guest
  selected gives the area and volume of the host alone.

Same installed tree and isolation as mol_surface_test.py.  Exit 77 (skip)
without an install or Xvfb.
"""
import math
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)

import apps                  # noqa: E402
import isolate               # noqa: E402
import orca_mo_test as base  # noqa: E402
import xdisplay              # noqa: E402
from mol_surface_test import states  # noqa: E402

DOCK = os.path.join(REPO, "data", "client", "examples", "docking", "hiv-protease-cyclic-urea",
                    "stored", "hiv_protease_xk263")
TOLERANCE = 0.005            # the same atoms give the same grid: equal up to rounding


def readMvm(path):
    """Per atom: (atom_list line, pdb_list line or None, attr line, type line)."""
    lines = open(path).read().split("\n")
    n = int([l for l in lines if l.startswith("num_atoms:")][0].split()[1])

    def block(key):
        for i, l in enumerate(lines):
            if l.startswith(key + ":"):
                return lines[i + 1:i + 1 + n]
        return [None] * n
    return list(zip(block("atom_list"), block("pdb_list"), block("attr_list"),
                    block("atom_type_list")))


def writeMvm(path, atoms):
    out = ["title: part", "type: molecule", "num_atoms: %d" % len(atoms),
           "atom_info: symbol cart", "atom_list: "] + [a[0] for a in atoms]
    if atoms and atoms[0][1] is not None:
        out += ["pdb_list: "] + [a[1] for a in atoms]
    out += ["attr_list:"] + [a[2] for a in atoms]
    out += ["atom_type_list:"] + [a[3] for a in atoms]
    out += ["num_bonds: 0", "bond_list: ", ""]
    open(path, "w").write("\n".join(out))


def hostGuest():
    """A closed carbon tube open at both ends, and a water molecule in it (39 atoms)."""
    atoms = []
    for z in (-1.4, 0.0, 1.4):
        for k in range(12):
            t = 2 * math.pi * (k + (0.5 if z == 0.0 else 0.0)) / 12
            atoms.append("C %.6f %.6f %.6f" % (4.2 * math.cos(t), 4.2 * math.sin(t), z))
    atoms += ["O 0.000000 0.000000 0.116077", "H 0.000000 0.765189 -0.468589",
              "H 0.000000 -0.765189 -0.468589"]
    return [(a, None, " 0.000000   1   0   0   0", "        1   1") for a in atoms]


def makeCalc(data, work, name, atoms):
    """The docking example's calculation with only these atoms and no results or outputs."""
    src = os.path.join(work, "src", name)
    shutil.copytree(DOCK, src, ignore=shutil.ignore_patterns(".DAV"))
    #  Outputs too: a missing GEOMTRACE is read from results.h5 (#883), and its
    #  1872-atom frame replaces a smaller chemsys.mvm (adoptTraceAtoms).
    for sub in ("Props", "Outputs"):
        for f in os.listdir(os.path.join(src, sub)):
            os.remove(os.path.join(src, sub, f))
    writeMvm(os.path.join(src, "Parameters", "chemsys.mvm"), atoms)
    return base.makeCalc(data, name, source=src)


def run(display, data, work, name, atoms, lines):
    url = makeCalc(data, work, name, atoms)
    out = os.path.join(work, name)
    os.makedirs(out, exist_ok=True)
    path = os.path.join(out, "script")
    open(path, "w").write("\n".join(["wait 5000", "molsurface show molecular",
                                     "molsurface wait"] + lines + ["quit"]) + "\n")
    res = apps.run(display, "builder", args=("-context", url), windowTimeout=120,
                   settle=120, env={"ECCE_OPEN_PANEL": "Surfaces", "ECCE_BUILDER_SCRIPT": path,
                                    "ECCE_TEST_DIALOG_CLOSE": "1"})
    log = res.log or ""
    s = states(log)
    if res.crashed or not s:
        print(log[-2000:])
    return s


def near(a, b):
    return abs(a - b) <= TOLERANCE * max(abs(b), 1e-9)


def main():
    if not os.path.exists(os.path.join(apps.WRAPPERS, "ecce-builder")):
        print("SKIP: no ecce-builder under %s" % apps.WRAPPERS)
        return 77
    if not shutil.which("Xvfb"):
        print("SKIP: no Xvfb")
        return 77
    isolate.apply(apps.INSTALL)
    os.environ["ECCE_NO_REAP"] = "1"
    os.environ["GTK_THEME"] = "Adwaita"
    work = tempfile.mkdtemp(prefix="part-surface-", dir=os.environ.get("ECCE_REALUSERHOME"))
    data = os.path.join(work, "data")
    os.makedirs(os.path.join(data, "users", "local"))
    os.environ["ECCE_LOCAL_DATA"] = data
    xdisplay.SCREEN = "1366x768x24"
    failures = []

    def check(ok, what):
        print("%s %s" % ("ok   " if ok else "FAIL ", what))
        if not ok:
            failures.append(what)
        return ok

    def get(s, i):
        return s[i] if len(s) > i else {}

    def num(x, key):
        try:
            return float(x.get(key, "nan"))
        except ValueError:
            return float("nan")

    complex_ = readMvm(os.path.join(DOCK, "Parameters", "chemsys.mvm"))
    ligand = [i for i, a in enumerate(complex_) if a[1] and a[1].split()[2] == "XK2"]
    protein = [i for i in range(len(complex_)) if i not in ligand]   # no water or ions here
    sel = ["select " + " ".join(str(i + 1) for i in ligand)]
    try:
        with xdisplay.Display() as display:
            subprocess.run([os.path.join(apps.INSTALL, "bin", "ecce-gateway-start")],
                           env=display.env(), timeout=180)
            check(len(ligand) == 46 and len(protein) == len(complex_) - 46,
                  "fixture: %d ligand atoms, %d protein atoms" % (len(ligand), len(protein)))
            s = run(display, data, work, "complex", complex_, [
                "molsurface of protein", "molsurface wait"] + sel + [
                "molsurface of selected", "molsurface wait",
                # As a frame change: every atom moves and the selection goes.
                "select 0", "translate 1.5 0 0", "wait 1000", "molsurface wait",
                # A later click on another atom.
                "select 5", "wait 1000", "molsurface state",
                "molsurface useselection", "molsurface wait"])
            whole, prot, lig = get(s, 0), get(s, 2), get(s, 4)
            moved, clicked, retaken = get(s, 5), get(s, 6), get(s, 8)
            check(whole.get("atoms") == str(len(complex_)),
                  "complex: all atoms (%s)" % whole.get("atoms"))
            check(prot.get("of") == "protein" and prot.get("atoms") == str(len(protein)),
                  "the protein: %d atoms, the ligand left out (%s)" % (len(protein), prot))
            check(num(prot, "area") > 0 and num(prot, "area") != num(whole, "area"),
                  "the protein's surface is not the complex's (%.1f vs %.1f A^2)"
                  % (num(prot, "area"), num(whole, "area")))
            check(lig.get("of") == "selected" and lig.get("atoms") == "46" and lig.get("selected") == "46",
                  "the selected atoms: the ligand's 46 (%s)" % lig)
            check(moved.get("atoms") == "46" and moved.get("busy") == "0"
                  and abs(num(moved, "area") - num(lig, "area")) <= 0.02 * num(lig, "area"),
                  "a frame change with the selection cleared keeps the ligand's surface (%s)" % moved)
            check(clicked.get("atoms") == "46" and clicked.get("selected") == "46"
                  and clicked.get("busy") == "0" and num(clicked, "area") == num(moved, "area"),
                  "a later click does not change the part (%s)" % clicked)
            check(retaken.get("atoms") == "1" and retaken.get("selected") == "1",
                  "Use selection takes the new selection (%s)" % retaken)
            alone = get(run(display, data, work, "ligand", [complex_[i] for i in ligand], []), 0)
            check(alone.get("atoms") == "46", "the ligand alone: 46 atoms (%s)" % alone)
            for key in ("area", "volume"):
                check(near(num(lig, key), num(alone, key)),
                      "the ligand's %s in the complex is that of the ligand alone (%.2f vs %.2f)"
                      % (key, num(lig, key), num(alone, key)))

            hg = hostGuest()
            s = run(display, data, work, "hostguest", hg, [
                "select 37 38 39", "molsurface of unselected", "molsurface wait"])
            both, host = get(s, 0), get(s, 2)
            check(both.get("atoms") == "39", "host with guest: all 39 atoms (%s)" % both)
            check(host.get("of") == "unselected" and host.get("atoms") == "36" and host.get("selected") == "3",
                  "all but the selected: the host's 36 atoms (%s)" % host)
            alone = get(run(display, data, work, "host", hg[:36], []), 0)
            check(alone.get("atoms") == "36", "the host alone: 36 atoms (%s)" % alone)
            #  Volume and polar area, not area: the water's own surface replaces the
            #  tube's inner surface it fills, so the area moves only ~1 %; the
            #  volume moves ~20 % and the polar area goes from 0 to the water's.
            check(abs(num(both, "volume") - num(alone, "volume")) > 0.05 * num(alone, "volume")
                  and num(both, "polar") > 0 and num(alone, "polar") == 0,
                  "the guest changes the surface (volume %.1f vs %.1f A^3, polar %.1f vs %.1f A^2)"
                  % (num(both, "volume"), num(alone, "volume"), num(both, "polar"), num(alone, "polar")))
            for key in ("area", "volume"):
                check(near(num(host, key), num(alone, key)),
                      "all but the guest: the %s of the host alone (%.2f vs %.2f)"
                      % (key, num(host, key), num(alone, key)))
    finally:
        shutil.rmtree(work, ignore_errors=True)
    print("FAILED: " + "; ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
