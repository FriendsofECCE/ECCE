#!/usr/bin/env python3
"""Builder: Refine, a quick optimisation by the optimiser a code pack offers (#1616).

    tests/apps/builder_refine_test.py [--build DIR] [--se ECCE-SE] [--keep]
Headless through ECCE_BUILDER_SCRIPT, four Builder runs:
  1. a distorted water (O-H 1.15 and 0.80 A, 120 degrees): `refine` must bring
     both O-H bonds to the GFN2-xTB length (0.96 +- 0.02 A), and one Edit > Undo
     must give back the old coordinates exactly (one undoable step);
  2. the same water with a uranium atom beside it: GFN2 has parameters up to Rn,
     so Refine refuses, names the element and changes nothing;
  3. no pack at all (ECCE_PACK_DIRS of three empty folders): no quick optimiser
     is offered, the button is disabled and `refine` refuses.
  4. an H changed to Cl while a slowed optimiser runs: the result is
     discarded, the coordinates stay.

Exit status 77 (skip) without Xvfb, the built Builder or ecce-se.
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

WATER = [("O", 0.0, 0.0, 0.0),
         ("H", 1.15, 0.0, 0.0),
         ("H", 0.80 * math.cos(math.radians(120)), 0.80 * math.sin(math.radians(120)), 0.0)]


def writeCar(path, atoms):
    counts = {}
    with open(path, "w") as f:
        f.write("!BIOSYM archive 3\nPBC=OFF\nrefine\n!DATE Thu Dec 31 "
                "12:00:00 2026\n")
        for sym, x, y, z in atoms:
            n = counts[sym] = counts.get(sym, 0) + 1
            f.write("%-6s %14.9f %14.9f %14.9f XXXX 1      %-2s      %-2s"
                    "  0.000\n" % ("%s%d" % (sym, n), x, y, z, sym.lower(), sym))
        f.write("end\nend\n")


def blocks(text):
    """The `coordsraw` dumps, in order: lists of the raw coordinate strings."""
    out = []
    for m in re.finditer(r"BUILDER: rawatom (\d+) (\S+) (\S+) (\S+)", text):
        if m.group(1) == "1":
            out.append([])
        if out:
            out[-1].append(m.groups()[1:])
    return out


def distance(block, i, j):
    a = [float(v) for v in block[i]]
    b = [float(v) for v in block[j]]
    return math.sqrt(sum((p - q) ** 2 for p, q in zip(a, b)))


def findSe(build, given):
    for cand in ([given] if given else []) + [
            os.path.join(build, "src", "xtb", "ecce-se"),
            os.path.join(build, "ecce-se"), os.path.join(build, "bin", "ecce-se")]:
        if cand and os.access(cand, os.X_OK):
            return cand
    return None


def tail(text):
    say("\n".join("      | " + l for l in text.splitlines()[-30:]))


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
    se = findSe(build, args.se)
    if not se:
        harness.skip("ecce-se is not built in %s" % build)
    import xdisplay

    s = harness.Session(build, "refine", {}, local=True, keep=args.keep)
    for exe in bo.GUI:
        harness.link(os.path.join(build, exe), os.path.join(s.home, "bin", exe))
    #  The Builder runs the optimiser from $ECCE_HOME/bin, as in an install.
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

        # 1. Water: refined to GFN2 lengths, and one undo restores it exactly.
        car = os.path.join(s.state, "water.car")
        writeCar(car, WATER)
        text = eb.runBuilder(s, env, wrappers, "water",
                             ["wait 3000", "coordsraw", "refinestate", "refine",
                              "wait 1000", "coordsraw", "undo", "wait 1000",
                              "coordsraw", "quit"], structure=car)
        state = re.findall(r"BUILDER: refinestate enabled=(\d) tip=(.*)", text)
        check(bool(state) and state[0][0] == "1",
              "Refine is enabled with the ECCE-SE pack (%s)" % (state,))
        done = re.findall(r"BUILDER: refine (\w+)(.*)", text)
        check(bool(done) and done[0][0] == "applied",
              "refine applied its result (%s)" % (done,))
        dumps = blocks(text)
        if not check(len(dumps) == 3 and all(len(d) == 3 for d in dumps),
                     "three coordinate dumps of 3 atoms (%d)" % len(dumps)):
            tail(text)
        else:
            before, after, undone = dumps
            oh = (distance(after, 0, 1), distance(after, 0, 2))
            check(all(abs(d - 0.96) <= 0.02 for d in oh),
                  "both O-H at the GFN2 length 0.96 +- 0.02 A (%.3f, %.3f)" % oh)
            hoh = math.degrees(math.acos(max(-1.0, min(1.0, sum(
                (float(after[1][k]) - float(after[0][k])) *
                (float(after[2][k]) - float(after[0][k])) for k in range(3)) /
                (oh[0] * oh[1])))))
            check(95.0 <= hoh <= 115.0, "H-O-H angle near 105 degrees (%.1f)" % hoh)
            check(undone == before,
                  "one undo restores the old coordinates exactly (%s / %s)"
                  % (before[1], undone[1]))

        # 2. An element without GFN2 parameters: refused, nothing changed.
        car = os.path.join(s.state, "uranium.car")
        writeCar(car, WATER + [("U", 6.0, 0.0, 0.0)])
        text = eb.runBuilder(s, env, wrappers, "uranium",
                             ["wait 3000", "coordsraw", "refine", "wait 1000",
                              "coordsraw", "quit"], structure=car)
        done = re.findall(r"BUILDER: refine (\w+)(.*)", text)
        check(bool(done) and done[0][0] == "refused" and "U" in done[0][1].split(),
              "an atom beyond Rn is refused and named (%s)" % (done,))
        dumps = blocks(text)
        check(len(dumps) == 2 and dumps[0] == dumps[1],
              "the refused refine leaves the coordinates (%d dumps)" % len(dumps))

        # 3. No pack offers a quick optimiser: the button is disabled.
        empty = [os.path.join(s.state, "nopacks", d) for d in ("user", "system", "ecce")]
        for d in empty:
            os.makedirs(d, exist_ok=True)
        car = os.path.join(s.state, "water.car")
        text = eb.runBuilder(s, env, wrappers, "nopack",
                             ["wait 3000", "refinestate", "refine", "wait 1000",
                              "quit"], structure=car,
                             extra={"ECCE_PACK_DIRS": os.pathsep.join(empty)})
        state = re.findall(r"BUILDER: refinestate enabled=(\d) tip=(.*)", text)
        check(bool(state) and state[0][0] == "0" and state[0][1].strip() != "",
              "without a pack Refine is disabled, with a tooltip (%s)" % (state,))
        done = re.findall(r"BUILDER: refine (\w+)(.*)", text)
        check(bool(done) and done[0][0] == "refused",
              "without a pack refine refuses (%s)" % (done,))

        # 4. An element changed in place while the optimiser runs keeps every
        #    coordinate: the result is for the old molecule and must be dropped.
        #    A slower optimiser leaves time for the change.
        slow = os.path.join(s.home, "bin", "ecce-se")
        os.remove(slow)
        with open(slow, "w") as f:
            f.write("#!/bin/sh\nsleep 4\nexec '%s' \"$@\"\n" % se)
        os.chmod(slow, 0o755)
        car = os.path.join(s.state, "water.car")
        text = eb.runBuilder(s, env, wrappers, "changed",
                             ["wait 3000", "coordsraw", "refine nowait", "wait 500",
                              "setelement 2 Cl", "refinewait", "wait 500",
                              "coordsraw", "quit"], structure=car)
        done = re.findall(r"BUILDER: refine (\w+)(.*)", text)
        check(bool(done) and done[0][0] == "discarded",
              "H changed to Cl during Refine: the result is discarded (%s)" % (done,))
        dumps = blocks(text)
        check(len(dumps) == 2 and dumps[0] == dumps[1],
              "the discarded refine leaves the coordinates (%d dumps)" % len(dumps))
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()
    say("FAILED: " + "; ".join(eb.failures) if eb.failures else "PASSED")
    return 1 if eb.failures else 0


if __name__ == "__main__":
    sys.exit(main())
