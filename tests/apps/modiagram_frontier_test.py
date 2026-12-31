#!/usr/bin/env python3
"""MO Diagram: the correlation diagram for small or symmetric molecules,
frontier levels for large low-symmetry ones, the full diagram on a pick (#1561).

The rule: the correlation diagram for at most six atoms other than H, or for
any point group other than C1, Cs, Ci and C2; else the frontier levels
HOMO-5 to LUMO+5 (six occupied and six empty, at most 12 levels, no
fragment columns, no lines).  An
atom pick always gets the full diagram.  Cases: benzene (6, D6h) and
methanol (2, low symmetry) keep it; Cr(CO)6 and SF6 (Oh) keep it as whole
molecules, with fragment columns and correlation lines; the enol of
acetylacetone (7, Cs) gets the frontier view; N2 (Lab 1) keeps its diagram
and its core levels by default.  The pick is not tested here: a pick has
drawn the full diagram since the frontier view came in.  Scene command "modiagram <name> frontier 0".  Same
installed tree and isolation as run_tests.py; exit 77 (skip) without an
install or Xvfb.
"""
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
from modiagram_panel_test import makeFrom   # noqa: E402
import xdisplay              # noqa: E402

EX = os.path.join(REPO, "data", "client", "examples")
MOFIX = os.path.join(REPO, "tests", "modiagram", "fixtures")
ACAC = os.path.join(EX, "organic", "keto-enol-tautomerism", "ecceqm-acac_enol",
                    "stored", "acac_enol")
#  (name, stored source, made from the water shell, frontier, core shown, symmetric)
CASES = (("benzene", os.path.join(EX, "organic", "bonding-in-hydrocarbons", "orca-benzene",
                                  "stored", "benzene"), False, False, False, False),
         ("methanol", os.path.join(MOFIX, "ecceqm-methanol"), True, False, False, False),
         ("n2", os.path.join(MOFIX, "ecceqm-n2"), True, False, True, False),
         ("crco6", os.path.join(MOFIX, "orca-crco6"), True, False, False, True),
         ("sf6", os.path.join(REPO, "tests", "ecceqm", "fixtures", "sf6"), False,
          False, False, True),
         ("acac_enol", ACAC, False, True, False, False))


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
    os.environ.pop("ECCE_MODIAGRAM_SHOWCORE", None)
    work = tempfile.mkdtemp(prefix="modiagram-frontier-",
                            dir=os.environ.get("ECCE_REALUSERHOME"))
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

    try:
        with xdisplay.Display() as display:
            subprocess.run([os.path.join(apps.INSTALL, "bin", "ecce-gateway-start")],
                           env=display.env(), timeout=180)
            for name, source, shell, frontier, core, symmetric in CASES:
                url = (makeFrom(data, name, source) if shell
                       else base.makeCalc(data, name, source=source))
                out = os.path.join(work, name)
                base.runBuilder(display, url, out, "hold 3\nmodiagram f frontier 0\n",
                                panel="MO Diagram")
                path = os.path.join(out, "f.txt")
                text = open(path).read().strip() if os.path.exists(path) else ""
                got = dict(kv.split("=") for kv in text.split() if "=" in kv)
                print("      %s: %s" % (name, text))
                if not check(got, "%s: the diagram was drawn" % name):
                    continue
                check(got.get("frontier") == ("1" if frontier else "0"),
                      "%s: %s diagram" % (name, "frontier" if frontier else "correlation"))
                if core:
                    check(int(got.get("core", "0")) > 0,
                          "%s: core levels shown by default, as before" % name)
                else:
                    check(got.get("core") == "0", "%s: no core section unless asked for" % name)
                if frontier:
                    check(0 < int(got["levels"]) <= 12, "%s: %s levels (at most 12)"
                          % (name, got["levels"]))
                    check(got["fragments"] == "0" and got["links"] == "0",
                          "%s: no fragment columns, no correlation lines" % name)
                elif symmetric:
                    #  Not a level count: SF6's degenerate levels fit the window.
                    check(int(got["fragments"]) > 0 and int(got["links"]) > 0,
                          "%s: fragment columns and correlation lines" % name)
                else:
                    check(int(got["links"]) > 0, "%s: correlation lines drawn" % name)
    finally:
        shutil.rmtree(work, ignore_errors=True)
    print("FAILED: " + "; ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
