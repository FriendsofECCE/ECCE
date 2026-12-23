#!/usr/bin/env python3
"""Build > Rotamers (#643): 2-methoxyphenol from SMILES. The rotamer with
O-H...OCH3 comes first with xtb (skipped without xtb), is put into the Builder,
and undo brings the drawn one back; the force field of Clean gives a list too.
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
