#!/usr/bin/env python3
"""A Builder save that only moves atoms keeps a calculation Ready (#1580).

A Ready Gaussian-16 calculation with Raman Activities ticked went back to
Created when one H was moved in the Builder and saved, and the Calculation
Editor then put the runtype details back at their defaults: the Raman tick
was lost.  Checked: after moving H2 by 0.1 A the state is still Ready, the
stored settings (Parameters/SetupParams) are unchanged, the input file has
the moved H and still asks for Raman, and the editor shows the tick
without the "structure has changed" warning.  Second case: adding an atom
still makes the calculation Created and the Builder says why; a changed
charge does too, and the editor then names the settings it reset.
Exit 77 (skip) without an install or Xvfb.
"""

import math
import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import fixture    # noqa: E402
import run_tests  # noqa: E402
import symmetry_find_test as sym  # noqa: E402
import calced_script_solvation_test as base  # noqa: E402

SOURCE = os.path.join(HERE, "fixtures", "calc-water-freq-g16")
RAMAN = "ES.Runtype.Vibration.ComputeRaman"


def deck(calc):
    found = []
    for root, _dirs, names in os.walk(calc):
        for n in names:
            if n.endswith(".g16in"):
                found.append(open(os.path.join(root, n), errors="replace").read())
    return "\n".join(found)


def state(calc):
    text = open(os.path.join(calc, ".ecce-meta"), errors="replace").read()
    m = re.search(r"ecce:state\t\t(\S+)", text)
    return m.group(1) if m else None


def setup(calc):
    path = os.path.join(calc, "Parameters", "SetupParams")
    return open(path, errors="replace").read() if os.path.exists(path) else ""


def atoms(text):
    """The Cartesian lines of a deck: [(symbol, x, y, z)]."""
    num = r"(-?\d+\.\d+)"
    return [(m.group(1), float(m.group(2)), float(m.group(3)), float(m.group(4)))
            for m in re.finditer(r"^\s*([A-Z][a-z]?)\s+%s\s+%s\s+%s\s*$"
                                 % (num, num, num), text, re.M)]


def oh2(text, shift=(0.0, 0.0, 0.0)):
    """|H2 - O| with H2 moved by shift."""
    a = atoms(text)
    if len(a) < 3:
        return None
    return math.dist(a[0][1:], [h + s for h, s in zip(a[1][1:], shift)])


def prepare(display, project, name):
    """A Ready copy whose editor has ticked Raman and written the deck."""
    calc = base.makeCalc(project, name, SOURCE)
    log = base.runScript(display, calc, [
        "details runtype", "ready", "wait 3000",
        "guiw " + RAMAN + " 1", "close-details", "ready",
        "button save", "wait 8000"])
    before = deck(calc)
    tail = run_tests._tail(log, 40)
    sym.check("FAIL" not in log, name + ": editor: every step worked", tail)
    sym.check(state(calc) == "Ready", name + ": editor: the calculation is "
              "Ready (%s)" % state(calc), tail)
    sym.check("Raman" in before, name + ": editor: the deck asks for Raman",
              before[:600] + "\n" + tail)
    want = oh2(before, (0.1, 0.0, 0.0))
    sym.check(want is not None, name + ": editor: the deck has O, H, H",
              before[:600])
    settings = setup(calc)
    sym.check(RAMAN + "|1|" in settings,
              name + ": editor: the Raman tick is stored", settings[:800])
    return calc, before, want, settings


def main():
    def checkApp(display, name, results, verbose=False):
        folder = os.path.join(fixture.stateDir(), "keep-ready-localdata")
        shutil.rmtree(folder, ignore_errors=True)
        project = os.path.join(folder, "users", "local", "p")
        os.makedirs(project)
        shutil.copy(base.PROJECT_META, os.path.join(project, ".ecce-meta"))
        os.environ["ECCE_LOCAL_DATA"] = folder
        restorePrefs = fixture.settleUpgradeNotices()
        try:
            calc, before, want, settings = prepare(display, project, "water")
            url = "file://" + calc + "/"

            # Case 1: move H2 by 0.1 A along x; only the geometry changes.
            log = sym.scripted(display, "builder", "ECCE_BUILDER_SCRIPT",
                               ["wait 4000", "select 2",
                                "translate 0.1 0 0 selected", "save",
                                "wait 4000", "quit"], url)
            tail = run_tests._tail(log, 30)
            after = deck(calc)
            sym.check(state(calc) == "Ready", "move: the calculation stays Ready "
                      "(%s)" % state(calc), tail)
            sym.check(setup(calc) == settings,
                      "move: the stored settings are unchanged", tail)
            d1 = oh2(after)
            sym.check(d1 is not None and want is not None
                      and abs(d1 - want) < 0.002 and abs(d1 - oh2(before)) > 0.002,
                      "move: the deck has the new O-H2 distance %s (%s)"
                      % (want, d1), after[:600] + "\n" + tail)
            sym.check("Raman" in after, "move: the deck still asks for Raman",
                      after[:600])
            log = base.runScript(display, calc, ["guivalue " + RAMAN])
            tail = run_tests._tail(log, 30)
            sym.check("CALCED: guivalue " + RAMAN + "=1" in log,
                      "move: the editor still has the Raman tick", tail)
            sym.check("structure has changed" not in log,
                      "move: the editor gives no structure warning", tail)
            sym.check(state(calc) == "Ready", "move: still Ready after the "
                      "editor (%s)" % state(calc), tail)

            # Case 2: an added atom is a different system.
            log = sym.scripted(display, "builder", "ECCE_BUILDER_SCRIPT",
                               ["wait 4000", "select -1",
                                "add H Tetrahedral 4 0 0", "save",
                                "wait 4000", "quit"], url)
            tail = run_tests._tail(log, 30)
            sym.check(state(calc) == "Created", "add: the calculation is Created "
                      "(%s)" % state(calc), tail)
            m = re.search(r"BUILDER: message: (.*Calculation Editor.*)", log)
            sym.check(m is not None and "number of atoms" in m.group(1)
                      and "runtype details" in m.group(1),
                      "add: the Builder says the atoms changed and the runtype "
                      "details are affected (%s)" % (m.group(1) if m else None),
                      tail)

            # Case 3: a changed charge (no open bonds, so the editor is ready
            # and reaches its reset branch).
            calc2, _b, _w, _s = prepare(display, project, "water2")
            log = sym.scripted(display, "builder", "ECCE_BUILDER_SCRIPT",
                               ["wait 4000", "charge 2", "save",
                                "wait 4000", "quit"], "file://" + calc2 + "/")
            tail = run_tests._tail(log, 30)
            sym.check(state(calc2) == "Created", "charge: the calculation is "
                      "Created (%s)" % state(calc2), tail)
            m = re.search(r"BUILDER: message: (.*Calculation Editor.*)", log)
            sym.check(m is not None and "charge changed" in m.group(1),
                      "charge: the Builder names the change (%s)"
                      % (m.group(1) if m else None), tail)
            log = base.runScript(display, calc2, ["guivalue " + RAMAN])
            tail = run_tests._tail(log, 30)
            sym.check(re.search(r"runtype details.*defaults", log) is not None
                      and "constraints" in log,
                      "charge: the editor names the settings that were reset",
                      tail)
        finally:
            restorePrefs()
            os.environ.pop("ECCE_LOCAL_DATA", None)
        if sym.failures:
            results.fail("builder-keep-ready", "%d wrong: %s"
                         % (len(sym.failures), "; ".join(sym.failures)))
    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "builder"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
