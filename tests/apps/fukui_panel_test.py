#!/usr/bin/env python3
"""Surfaces panel: deformation density (#801) and Fukui functions (#802).

Formaldehyde with its two ions beside it offers all six views; each draws a
surface, and the note under the field list names the atoms.  Alone in its
folder it offers the deformation density and the two frontier views only.

    tests/apps/fukui_panel_test.py

Exit status 77 (CTest SKIP) without an install or Xvfb.
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)

import apps       # noqa: E402
import isolate    # noqa: E402
import xdisplay   # noqa: E402
import orca_mo_test as omo   # noqa: E402

FIXTURES = os.path.join(ROOT, "tests", "tdat", "fukui-fixtures")
IONS = ("_electron_added", "_electron_removed")
DEFORMATION = "Deformation density (molecule minus free atoms)"
#  label, tag, signed (two lobes), words the note must have
ALONE = ((DEFORMATION, "deformation", True, ("Free atoms:",)),
         ("Fukui f+ (from the LUMO)", "lumo", False, ("Drawn from MO 9",)),
         ("Fukui f- (from the HOMO)", "homo", False, ("Drawn from MO 8",)))
WITH_IONS = (("Fukui f+", "plus", True, ("Mulliken", "C1 0.28")),
             ("Fukui f-", "minus", True, ("Mulliken", "O2 0.43")),
             ("Dual descriptor", "dual", True, ("Mulliken", "C1 0.22")))

failures = []


def check(ok, what):
    print("%s %s" % ("ok   " if ok else "FAIL ", what))
    if not ok:
        failures.append(what)


def text(out, name):
    path = os.path.join(out, name + ".txt")
    return open(path, errors="replace").read() if os.path.exists(path) else ""


def views(display, url, out, wanted):
    #  "mopanel" draws and logs the frames; "motable" writes the panel's texts.
    scene = "".join("mofield %s\nmopanel d_%s\nmosurf s_%s\nmotable %s\n"
                    % (label, tag, tag, tag)
                    for label, tag, _, _ in wanted)
    res = omo.runBuilder(display, url, out, scene)
    for label, tag, signed, words in wanted:
        panel, surf = text(out, tag), omo.readState(out, "s_" + tag) or {}
        check(int(surf.get("surface_nodes", "0")) >= 1, "%s: a surface is drawn" % label)
        low, high = float(surf.get("grid_min", "nan")), float(surf.get("grid_max", "nan"))
        check(high > 0.02 and (low < -0.02 if signed else low >= 0),
              "%s: values from %g to %g" % (label, low, high))
        check(all(w in panel for w in words), "%s: the note has %s" % (label, words))
        for name in ("view", "compute", "coeff"):
            c = next((l.split() for l in panel.splitlines() if l.startswith("control " + name)), None)
            v = dict(zip(c[2::2], map(int, c[3::2]))) if c else {}
            check(v and v["shown"] and v["left"] + v["width"] <= v["panel"] and
                  (name == "view" or v["width"] >= v["best"]),
                  "%s: '%s' is whole and inside the panel (%s)" % (label, name, v))
    if failures:
        print(res.log[-3000:])
    return [l for l in text(out, wanted[0][1]).splitlines() if l.startswith("fieldTypes")]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    options = parser.parse_args()
    if not os.path.exists(os.path.join(apps.WRAPPERS, "ecce-builder")):
        print("SKIP: no ecce-builder under %s" % apps.WRAPPERS)
        return 77
    if not shutil.which("Xvfb"):
        print("SKIP: no Xvfb")
        return 77
    settings = isolate.apply(apps.INSTALL)
    print(isolate.describe(settings))
    os.environ["ECCE_NO_REAP"] = "1"
    os.environ["GTK_THEME"] = "Adwaita"
    work = tempfile.mkdtemp(prefix="fukuipanel-", dir=os.environ.get("ECCE_REALUSERHOME"))
    data = os.path.join(work, "data")
    os.makedirs(os.path.join(data, "users", "local"))
    os.environ["ECCE_LOCAL_DATA"] = data
    xdisplay.SCREEN = "1366x768x24"
    try:
        with xdisplay.Display(screen="1366x768x24") as display:
            subprocess.run([os.path.join(apps.INSTALL, "bin", "ecce-gateway-start")],
                           env=display.env(), timeout=180)
            try:
                url = omo.makeCalc(data, "h2co", source=os.path.join(FIXTURES, "h2co"))
                types = views(display, url, os.path.join(work, "alone"), ALONE)
                check(bool(types) and "Dual descriptor" not in types[0] and
                      not types[0].endswith("Fukui f-"),
                      "without the ions only the frontier views: %r" % types)
                calc = next(os.path.join(d, "h2co") for d, subs, _ in os.walk(data)
                            if "h2co" in subs)
                for ion in IONS:
                    shutil.copytree(os.path.join(FIXTURES, "h2co" + ion), calc + ion)
                types = views(display, url, os.path.join(work, "ions"), WITH_IONS)
                check(bool(types) and "| Fukui f+ | Fukui f- | Dual descriptor" in types[0],
                      "with the ions all views: %r" % types)
            finally:
                subprocess.run([os.path.join(apps.INSTALL, "bin", "ecce-gateway-stop")],
                               env=display.env(), timeout=120)
    finally:
        shutil.rmtree(work, ignore_errors=True)
    print("FAILED: " + ", ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
