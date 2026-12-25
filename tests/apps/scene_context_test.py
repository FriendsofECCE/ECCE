#!/usr/bin/env python3
"""Scene commands after a change of calculation, and the spin density of a
calculation without occupations.

1. A scene script (ECCE_VIEWER_SCENE) opens benzene from water with `context`;
   the scene commands after it must describe benzene.
2. `mo spin` in a calculation that has orbitals but no ORBOCC (one that was
   prepared, or whose output lacks them) must say so and leave the Builder
   running.

Same installed tree and isolation as run_tests.py.  Exit 77 without an install
or Xvfb.
"""
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps                  # noqa: E402
import isolate               # noqa: E402
import mol_surface_test as mol  # noqa: E402
import orca_mo_test as base  # noqa: E402
import xdisplay              # noqa: E402


def main():
    if not os.path.exists(os.path.join(apps.WRAPPERS, "ecce-builder")) or not shutil.which("Xvfb"):
        print("SKIP: no ecce-builder or no Xvfb")
        return 77
    isolate.apply(apps.INSTALL)
    os.environ["ECCE_NO_REAP"] = "1"
    work = tempfile.mkdtemp(prefix="scene-context-", dir=os.environ.get("ECCE_REALUSERHOME"))
    data = os.path.join(work, "data")
    os.makedirs(os.path.join(data, "users", "local"))
    os.environ["ECCE_LOCAL_DATA"] = data
    failures = []

    def check(ok, what):
        print("%s %s" % ("ok   " if ok else "FAIL ", what))
        if not ok:
            failures.append(what)

    def builder(display, url, script, variable):
        path = os.path.join(work, "script")
        with open(path, "w") as f:
            f.write(script)
        return apps.run(display, "builder", args=("-context", url), windowTimeout=120, settle=60,
                        env={variable: path, "ECCE_VIEWER_SCENE_OUT": work, "ECCE_TEST_DIALOG_CLOSE": "1"})

    try:
        with xdisplay.Display() as display:
            subprocess.run([os.path.join(apps.INSTALL, "bin", "ecce-gateway-start")],
                           env=display.env(), timeout=180)
            water = base.makeCalc(data, "h2o_monomer", source=os.path.join(mol.WATER, "stored", "h2o_monomer"))
            benzene = base.makeCalc(data, "benzene", source=os.path.join(mol.BENZENE, "stored", "benzene"))
            res = builder(display, water, "atomlook before\ncontext %s\natomlook after\n" % benzene,
                          "ECCE_VIEWER_SCENE")
            lines = []
            for name in ("before", "after"):
                path = os.path.join(work, name + ".txt")
                lines.append(len(open(path).readlines()) if os.path.exists(path) else -1)
            check(not res.crashed and lines == [3, 12], "after `context` the scene is benzene's: atoms %s" % lines)
            if lines != [3, 12]:
                print((res.log or "")[-1500:])

            bare = base.makeCalc(data, "bare", source=os.path.join(mol.WATER, "stored", "h2o_monomer"))
            for name in ("ORBOCC", "ORBOCCBETA"):
                path = os.path.join(bare[len("file://"):], "Props", name)
                if os.path.exists(path):
                    os.remove(path)
            res = builder(display, bare, "wait 4000\nmo spin\nexpect atoms 3\nquit\n", "ECCE_BUILDER_SCRIPT")
            log = res.log or ""
            check(not res.crashed and "needs the occupations" in log and "expect atoms 3" in log,
                  "`mo spin` without occupations is refused and the Builder runs on")
            if res.crashed or "no field computed" not in log:
                print(log[-1500:])
    finally:
        shutil.rmtree(work, ignore_errors=True)
    print("FAILED: " + "; ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
