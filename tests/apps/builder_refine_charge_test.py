#!/usr/bin/env python3
"""Builder: Refine uses the structure's own charge (#1616).

    tests/apps/builder_refine_charge_test.py [--build DIR] [--se ECCE-SE] [--keep]
Headless through ECCE_BUILDER_SCRIPT, Builders with no calculation:
  1. [MoO4]2- from the Structure Library file given on the command line;
  2. the same ion put in with Add Structure (library + click), and imported
     beside a water (the charges add);
  3. methylammonium from SMILES, C[NH3+] (the formal charges);
  4. a water: no charge of its own, refined as neutral.
Each Refine must be applied, and its line must name the charge it used:
"Refined with GFN2-xTB (charge −2)." Before, a library ion went to the
optimiser as neutral.

Exit status 77 (skip) without Xvfb, the built Builder or ecce-se.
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
import builder_refine_test as rt  # noqa: E402
import harness  # noqa: E402
from harness import say  # noqa: E402

check = eb.check

FOLDER = "Inorganic/Polyoxometalates/Monomers_and_aqua_ions"
ION = os.path.join(REPO, "data", "client", "StructureLibrary", *FOLDER.split("/"), "MoO4_2-.mvm")


def charge(text):
    """The outcome of the refine and the charge its line names ('-2', '+1', '0')."""
    done = re.findall(r"BUILDER: refine (\w+) (.*)", text)
    if not done:
        return None, None
    m = re.search(r"\(charge ([^,)]*)", done[0][1])
    q = m.group(1) if m else None
    if q is not None:
        q = q.replace("−", "-").replace("â\u0088\u0092", "-")
    return done[0][0], q


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", default=os.path.join(REPO, "build-cmake"))
    ap.add_argument("--se", help="the ecce-se program")
    ap.add_argument("--keep", action="store_true")
    args = ap.parse_args()
    build = os.path.abspath(args.build)
    if not shutil.which("Xvfb"):
        harness.skip("Xvfb is not installed")
    harness.prerequisites(build, ())
    if not os.access(os.path.join(build, "builder"), os.X_OK):
        harness.skip("builder is not built in %s" % build)
    se = rt.findSe(build, args.se)
    if not se:
        harness.skip("ecce-se is not built in %s" % build)
    import xdisplay

    s = harness.Session(build, "refinecharge", {}, local=True, keep=args.keep)
    for exe in bo.GUI:
        harness.link(os.path.join(build, exe), os.path.join(s.home, "bin", exe))
    harness.link(se, os.path.join(s.home, "bin", "ecce-se"))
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
        water = os.path.join(s.state, "water.car")
        rt.writeCar(water, rt.WATER)
        # Away from the origin, where an imported structure is placed.
        away = os.path.join(s.state, "away.car")
        rt.writeCar(away, [(e, x + 8.0, y, z) for e, x, y, z in rt.WATER])

        cases = [
            ("file", "[MoO4]2- opened from its library file", "-2",
             ["wait 3000", "refine", "wait 500", "quit"], ION),
            ("library", "[MoO4]2- put in with Add Structure", "-2",
             ["wait 3000", "select -1", "library %s MoO4_2-" % FOLDER, "libatom -1",
              "click", "wait 500", "refine", "wait 500", "quit"], None),
            ("import", "[MoO4]2- imported beside a water", "-2",
             ["wait 3000", "import " + ION, "wait 500", "refine", "wait 500", "quit"], away),
            ("smiles", "C[NH3+] from SMILES", "+1",
             ["wait 3000", "smiles C[NH3+]", "wait 500", "refine", "wait 500", "quit"], None),
            ("water", "a water with no charge of its own", "0",
             ["wait 3000", "refine", "wait 500", "quit"], water),
        ]
        for name, what, want, lines, structure in cases:
            text = eb.runBuilder(s, env, wrappers, name, lines, structure=structure)
            outcome, q = charge(text)
            if not check(outcome == "applied" and q == want,
                         "%s: refined with charge %s (%s, %s)" % (what, want, outcome, q)):
                rt.tail(text)
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()
    say("FAILED: " + "; ".join(eb.failures) if eb.failures else "PASSED")
    return 1 if eb.failures else 0


if __name__ == "__main__":
    sys.exit(main())
