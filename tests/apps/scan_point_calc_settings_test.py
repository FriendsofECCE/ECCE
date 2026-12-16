#!/usr/bin/env python3
"""
Relaxed Scan > New calculation from this point keeps the source's settings and
none of its files (#1457).

An ORCA scan (B3LYP, D3BJ, an angle scan) is saved by the editor, then marked
complete with stored scan results.  The Builder's `scancalc` makes the copy.
The copy must have no input deck (the scan's own would repeat the scan) and
its first Save must write a deck that still has D3BJ and no scan, with no
"edited input file was kept" answer.

Same installed tree, isolation and services as run_tests.py.  Exit 77 (skip)
without an install or Xvfb.
"""

import math
import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tests", "launch"))

import fixture    # noqa: E402
import run_tests  # noqa: E402
import symmetry_find_test as sym  # noqa: E402
import calced_constraints_line_test as cl  # noqa: E402
import scan_panel_test as sp  # noqa: E402


def deck(calc):
    inputs = os.path.join(calc, "Inputs")
    names = sorted(f for f in os.listdir(inputs) if f.endswith(".orcain")) \
        if os.path.isdir(inputs) else []
    return os.path.join(inputs, names[0]) if names else None


def waterFrames(angles, bond=0.96):
    out = []
    for a in angles:
        x = bond * math.sin(math.radians(a) / 2)
        y = bond * math.cos(math.radians(a) / 2)
        out.append([[0.0, 0.0, 0.0], [x, y, 0.0], [-x, y, 0.0]])
    return out


def main():
    def checkApp(display, name, results, verbose=False):
        folder = os.path.join(fixture.stateDir(), "scanpointcalc-localdata")
        shutil.rmtree(folder, ignore_errors=True)
        project = os.path.join(folder, "users", "local", "p")
        os.makedirs(project)
        shutil.copy(cl.PROJECT_META, os.path.join(project, ".ecce-meta"))
        os.environ["ECCE_LOCAL_DATA"] = folder
        restorePrefs = fixture.settleUpgradeNotices()
        try:
            src = cl.makeCalc(project, "scan", os.path.join(cl.FIX, "calc-orca-water-ccpvdz"))
            os.makedirs(os.path.join(src, "Inputs"), exist_ok=True)

            def edit(calc, steps):
                # "keep" answers the hand-edit question so a bug cannot hang the run.
                os.environ["ECCE_CALCED_HANDEDIT"] = "keep"
                try:
                    return sym.scripted(display, "calced", "ECCE_CALCED_SCRIPT",
                                        ["wait 9000"] + steps + ["wait 6000", "quit"],
                                        "file://" + calc + "/")
                finally:
                    os.environ.pop("ECCE_CALCED_HANDEDIT", None)

            log = edit(src, ["ready", "gui ES.Theory.SCF.Dispersion D3BJ", "button save"])
            text = open(deck(src), errors="replace").read() if deck(src) else ""
            sym.check("D3BJ" in text and "scan" in text.lower(),
                      "the source deck has D3BJ and the scan", run_tests._tail(log, 30))

            # The source is a finished scan with five stored points.
            meta = os.path.join(src, ".ecce-meta")
            body = open(meta, errors="surrogateescape").read()
            body = re.sub(r"(ecce:state\t\t)[^\n]*", r"\g<1>Complete", body)
            open(meta, "w", errors="surrogateescape").write(body)
            angles = [104.5 + 5 * i for i in range(5)]
            props = os.path.join(src, "Props")
            os.makedirs(props, exist_ok=True)
            energies = [-76.3 + 0.001 * i for i in range(5)]
            for key, content in (
                    ("SCANCOORD", sp.vector("SCANCOORD", angles, "Degree")),
                    ("SCANENERGY", sp.vector("SCANENERGY", energies, "Hartree")),
                    ("SCANGEOM", sp.tsvector(waterFrames(angles)))):
                with open(os.path.join(props, key), "w") as h:
                    h.write(content)

            log = sym.scripted(display, "builder", "ECCE_BUILDER_SCRIPT",
                               ["wait 6000", "scancalc 2", "wait 1500", "quit"],
                               "file://" + src + "/",
                               env={"ECCE_PANEL_MODE": "detail",
                                    "ECCE_OPEN_PANEL": "Relaxed Scan"})
            new = os.path.join(project, "scan_point_3")
            sym.check("scancalc 2 url=" in log and os.path.isdir(new),
                      "scancalc made scan_point_3", run_tests._tail(log, 30))
            if not os.path.isdir(new):
                return
            sym.check(deck(new) is None,
                      "the copy has no input deck of the scan (%s)" % deck(new))
            sym.check(sp.metaValue(new, "state") == "Created",
                      "the copy is Created (%s)" % sp.metaValue(new, "state"))

            log = edit(new, ["ready", "button save"])
            made = deck(new)
            text = open(made, errors="replace").read() if made else ""
            sym.check(made is not None, "the first Save writes a deck",
                      run_tests._tail(log, 30))
            sym.check("D3BJ" in text, "the new deck keeps the D3BJ dispersion")
            sym.check("scan" not in text.lower(), "the new deck does not repeat the scan")
        finally:
            restorePrefs()
            os.environ.pop("ECCE_LOCAL_DATA", None)
        if sym.failures:
            results.fail("scan-point-calc-settings", "%d wrong: %s"
                         % (len(sym.failures), "; ".join(sym.failures)))
    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "calced"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
