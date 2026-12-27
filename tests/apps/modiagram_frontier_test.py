#!/usr/bin/env python3
"""MO Diagram: the correlation diagram for small molecules, frontier levels beyond (#1561).

Benzene (six atoms other than H) keeps the correlation diagram; the enol of
acetylacetone (seven) gets the frontier-level diagram: HOMO-5 to LUMO+5,
at most 11 levels, no fragment columns, no correlation lines.  The core
section is drawn only when asked for.  Scene command "modiagram <name>
frontier 0".  Same installed tree and isolation as run_tests.py; exit 77
(skip) without an install or Xvfb.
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
import xdisplay              # noqa: E402

EX = os.path.join(REPO, "data", "client", "examples")
CASES = (("benzene", os.path.join(EX, "organic", "bonding-in-hydrocarbons", "orca-benzene",
                                  "stored", "benzene"), False),
         ("acac_enol", os.path.join(EX, "organic", "keto-enol-tautomerism", "ecceqm-acac_enol",
                                    "stored", "acac_enol"), True))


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

    try:
        with xdisplay.Display() as display:
            subprocess.run([os.path.join(apps.INSTALL, "bin", "ecce-gateway-start")],
                           env=display.env(), timeout=180)
            for name, source, frontier in CASES:
                url = base.makeCalc(data, name, source=source)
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
                check(got.get("core") == "0", "%s: no core section unless asked for" % name)
                if frontier:
                    check(0 < int(got["levels"]) <= 11, "%s: %s levels (at most 11)"
                          % (name, got["levels"]))
                    check(got["fragments"] == "0" and got["links"] == "0",
                          "%s: no fragment columns, no correlation lines" % name)
                else:
                    check(int(got["links"]) > 0, "%s: correlation lines drawn" % name)
    finally:
        shutil.rmtree(work, ignore_errors=True)
    print("FAILED: " + "; ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
