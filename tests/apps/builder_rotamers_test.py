#!/usr/bin/env python3
"""Build > Rotamers (#643): 2-methoxyphenol from SMILES. The rotamer with
O-H...OCH3 comes first with xtb (skipped without xtb), is put into the Builder,
and undo brings the drawn one back; the force field of Clean gives a list too.
Also Complete Shell with Water, Ligands round an Ion and Ion Sites on a Cluster.
Exit status 77 (skip) without Xvfb or the built Builder.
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

import builder_edit_bugs_test as eb  # noqa: E402
import builder_overlay_test as bo  # noqa: E402
import harness  # noqa: E402
from harness import say  # noqa: E402

check = eb.check


def atoms(path):
    rows = [l.split() for l in open(path).read().splitlines()[2:] if l.split()]
    return [(r[0], tuple(float(v) for v in r[1:4])) for r in rows]


def ligands(s, env, wrappers, out):
    """Build > Ligands round an Ion: two waters on a lone Li+."""
    ion = os.path.join(s.state, "lithium.xyz")
    with open(ion, "w") as handle:
        handle.write("1\n\nLi 0 0 0\n")
    text = eb.runBuilder(
        s, env, wrappers, "ligands",
        ["wait 3000", "ligands 2 starts 4", "wait 500", "savexyz " + out + ".5",
         "key viewer undo", "wait 500", "savexyz " + out + ".6", "quit"],
        None, structure=ion)
    check(re.search(r"BUILDER: ligands ion=Li donor=O count=2 charge=1 starts=4 "
                    r"optimised=[1-4] different=[1-4] method=GFN2-xTB", text),
          "the search with two waters on Li+ reported")
    check(re.search(r"BUILDER: ligands 0\.0 kJ/mol 2 O at 1\.[789]", text),
          "both waters touch Li+ in the lowest one")
    rows = atoms(out + ".5")
    li = [p for e, p in rows if e == "Li"]
    gaps = [math.dist(li[0], p) for e, p in rows if e == "O"]
    check(len(rows) == 7 and len(gaps) == 2 and all(1.7 < g < 2.0 for g in gaps),
          "Li(H2O)2 is in the Builder (%s)" % gaps)
    check(len(atoms(out + ".6")) == 1, "undo leaves the ion alone")
    return text


def ion_sites(s, env, wrappers, out):
    """Build > Ion Sites on a Cluster: Na+ goes to the pocket of [Mo6O19]2-,
    over a face of the octahedron."""
    rows = [("O", (0.0, 0.0, 0.0))]
    for r, element in ((2.32, "Mo"), (4.0, "O")):
        for k in range(3):
            for v in (r, -r):
                rows.append((element, tuple(v if i == k else 0.0 for i in range(3))))
    for a in (1.87, -1.87):
        for b in (1.87, -1.87):
            rows += [("O", (a, b, 0.0)), ("O", (a, 0.0, b)), ("O", (0.0, a, b))]
    cluster = os.path.join(s.state, "hexamolybdate.xyz")
    with open(cluster, "w") as handle:
        handle.write("%d\n\n" % len(rows) + "".join(
            "%s %.4f %.4f %.4f\n" % ((e,) + p) for e, p in rows))
    text = eb.runBuilder(
        s, env, wrappers, "ionsites",
        ["wait 3000", "ionsites Na clustercharge -2 starts 8", "wait 500",
         "savexyz " + out + ".7", "key viewer undo", "wait 500", "savexyz " + out + ".8",
         "ionsites Na clustercharge -2 starts 8 use pocket", "wait 500",
         "savexyz " + out + ".9", "quit"],
        None, structure=cluster)
    check(len(re.findall(r"BUILDER: ionsites ion=Na charge=1 cluster=-2 starts=8 "
                         r"settled=[78] .*different=1\b", text)) == 2,
          "the scan found one kind of site, twice")
    check(re.search(r"BUILDER: ionsite 0\.0 kJ/mol starts=\d pocket: 3 O at 3\.", text),
          "the pocket touches three O")
    after = atoms(out + ".7")
    centre = [p for e, p in after if e == "Mo"]
    centre = [sum(p[k] for p in centre) / 6 for k in range(3)]
    na = [[abs(p[k] - centre[k]) for k in range(3)] for e, p in after if e == "Na"]
    check(len(after) == 26 and len(na) == 1 and max(na[0]) - min(na[0]) < 0.05,
          "Na+ is over a face (%s)" % na)
    check(len(atoms(out + ".8")) == 25, "undo takes the ion away")
    check(len(atoms(out + ".9")) == 26, "the lowest pocket was put in again")
    return text


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", default=os.environ.get(
        "ECCE_TEST_BUILD", os.path.join(REPO, "build-cmake")))
    ap.add_argument("--keep", action="store_true")
    args = ap.parse_args()
    build = os.path.abspath(args.build)
    if not shutil.which("Xvfb"):
        harness.skip("Xvfb is not installed")
    harness.prerequisites(build, ())
    if not os.access(os.path.join(build, "builder"), os.X_OK):
        harness.skip("builder is not built in %s" % build)
    import xdisplay

    s = harness.Session(build, "rotamers", {}, local=True, keep=args.keep)
    for exe in bo.GUI + ("autosym", "cleansym", "cleansym_cpp", "genmollat", "genmollat_cpp"):
        if os.path.exists(os.path.join(build, exe)):
            harness.link(os.path.join(build, exe), os.path.join(s.home, "bin", exe))
    wrappers = os.path.join(s.state, "wrappers")
    shutil.rmtree(wrappers, ignore_errors=True)
    shutil.copytree(os.path.join(build, "wrappers"), wrappers)
    for entry in os.listdir(wrappers):
        os.chmod(os.path.join(wrappers, entry), 0o755)
    display = None
    text = ""
    try:
        if not s.services(True):
            check(False, "services came up")
            return 1
        xdisplay.SCREEN = "1366x768x24"
        display = xdisplay.Display().__enter__()
        env = s.env({"DISPLAY": display.name, "GTK_THEME": "Adwaita",
                     # else opening an .xyz file waits for its unit to be chosen
                     "ECCE_TEST_XYZ_UNITS": "angstrom",
                     "PATH": wrappers + os.pathsep + s.env()["PATH"]})
        out = os.path.join(s.state, "rotamer")

        text = eb.runBuilder(
            s, env, wrappers, "rotamers",
            ["wait 3000", "smiles COc1ccccc1O", "wait 500", "savexyz " + out + ".0",
             "rotamers forcefield use 0", "rotamers", "wait 500", "savexyz " + out + ".1",
             "key viewer undo", "wait 500", "savexyz " + out + ".2", "quit"],
            None, structure=None)
        runs = re.findall(r"BUILDER: rotamers starts=(\d+) optimised=(\d+) "
                          r"different=(\d+) method=(.*)", text)
        energies = [float(e) for e in re.findall(r"BUILDER: rotamer (\S+) kJ/mol", text)]
        check(len(runs) == 2, "two searches reported (%s)" % runs)
        if len(runs) == 2:
            check("force field" in runs[0][3] and int(runs[0][2]) > 0,
                  "the force field gives rotamers")
            first = int(runs[0][2])
            check(energies[first] == 0.0 and
                  energies[first:] == sorted(energies[first:]), "lowest first, from 0")

        def oh_to_other(path):
            atoms = [l.split() for l in open(path).read().splitlines()[2:] if l.split()]
            xyz = [(a[0], tuple(float(v) for v in a[1:4])) for a in atoms]
            os_ = [q for e, q in xyz if e == "O"]
            for e, p in xyz:
                near = sorted(math.dist(p, q) for q in os_)
                if e == "H" and near[0] < 1.2:
                    return near[1]
            return 99.0
        if len(runs) == 2 and shutil.which("xtb"):
            check("xTB" in runs[1][3], "xtb was used")
            check(energies[int(runs[0][2])] == 0.0 and oh_to_other(out + ".1") < 2.3,
                  "O-H...OCH3 comes first (H...O %.2f)" % oh_to_other(out + ".1"))
        check(abs(oh_to_other(out + ".2") - oh_to_other(out + ".0")) < 0.01,
              "undo brings the drawn rotamer back")
        ion = os.path.join(s.state, "aqua.xyz")
        with open(ion, "w") as handle:
            handle.write("3\n\nNi 0 0 0\nCl 2.35 0 0\nCl 0 2.35 0\n")
        text += eb.runBuilder(
            s, env, wrappers, "watershell",
            ["wait 3000", "watershell 4 distance 2.06", "wait 500", "savexyz " + out + ".3",
             "key viewer undo", "wait 500", "savexyz " + out + ".4", "quit"],
            None, structure=ion)
        check("watershell ion=1 donors=2 waters=4 distance=2.060 atoms=15" in text,
              "four waters added to NiCl2")
        rows = [l.split() for l in open(out + ".3").read().splitlines()[2:] if l.split()]
        ni = [tuple(map(float, r[1:4])) for r in rows if r[0] == "Ni"][0]
        gaps = [math.dist(ni, tuple(map(float, r[1:4]))) for r in rows if r[0] == "O"]
        check(len(gaps) == 4 and all(abs(g - 2.06) < 0.002 for g in gaps),
              "at 2.06 A (%s)" % gaps)
        check(open(out + ".4").read().split()[0] == "3", "undo takes them away")
        if shutil.which("xtb"):
            text += ligands(s, env, wrappers, out)
            text += ion_sites(s, env, wrappers, out)
        check("FAIL" not in "\n".join(l for l in text.splitlines()
                                       if "ECCE_BUILDER_SCRIPT" in l),
              "no script step failed")
        if eb.failures:
            say("\n".join("      | " + l for l in text.splitlines()[-30:]))
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()
    say("FAILED: " + "; ".join(eb.failures) if eb.failures else "PASSED")
    return 1 if eb.failures else 0


if __name__ == "__main__":
    sys.exit(main())
