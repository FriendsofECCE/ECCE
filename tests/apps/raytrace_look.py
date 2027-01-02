#!/usr/bin/env python3
"""
Pictures for judging the ray tracer's looks by eye, not a ctest test:
benzene, ethene, the water HOMO and ibuprofen (33 atoms, with its molecular
surface), each as the viewer draws it (<name>-viewer.png) and ray-traced
plain, soft and publication (<name>-<look>.png) at twice the view's size,
plus soft pictures at 1200 x 900 for the timings printed at the end.

    run-offload.sh --host H <sha> apptest tests/apps/raytrace_look.py

Pictures go to RAYTRACE_KEEP, or else to raytrace-look beside
$ECCE_TEST_HOME; with RAYTRACE_SCENES the scenes too (ECCE_RAYTRACE_DUMP).
"""

import os
import re
import shutil
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps       # noqa: E402
import fixture    # noqa: E402
import run_tests  # noqa: E402
from ecceqm_builder_test import installLocal   # noqa: E402

CALCS = {"water": os.path.join(HERE, "fixtures", "calc-water-opt"),
         "edit": os.path.join(HERE, "fixtures", "calc-water-opt")}
LOOKS = """saveimage {out}/{name}-viewer.png 1 white
raytrace {out}/{name}-plain.png plain white
raytrace {out}/{name}-soft.png white
raytrace {out}/{name}-publication.png publication white
raytrace {out}/{name}-soft1200.png 1200 900 white
"""
BONDS = """wait 3000
background 1 1 1
smiles {smiles}
wait 1500
style Ball And Stick
menu Options|Show Bond Orders Used by Clean
wait 1000
""" + LOOKS + "quit\n"
HOMO = """windowsize 900 700
background 1 1 1
viewall
moselect 5
mopanel compute
hold 2
""" + LOOKS
SURFACE = """wait 3000
background 1 1 1
select 1 2 3
key delete
wait 500
smiles {smiles}
wait 2000
style Ball And Stick
molsurface show molecular
molsurface wait
molsurface state
wait 1000
""" + LOOKS + "quit\n"


def main():
    def checkApp(display, name, results, verbose=False):
        folder = os.path.join(fixture.stateDir(), "raytrace-look")
        urls = installLocal(folder, CALCS)
        # A finished calculation is read-only; ibuprofen replaces the water in a copy.
        meta = os.path.join(urls["edit"][len("file://"):], ".ecce-meta")
        with open(meta) as h:
            text = h.read()
        with open(meta, "w") as h:
            h.write(text.replace("ecce:state\t\tComplete", "ecce:state\t\tCreated"))
        os.environ["ECCE_LOCAL_DATA"] = folder
        restore = fixture.settleUpgradeNotices()
        home = os.environ.get("ECCE_TEST_HOME")
        dest = os.environ.get("RAYTRACE_KEEP") or os.path.join(
            os.path.dirname(home.rstrip("/")) if home else tempfile.gettempdir(), "raytrace-look")
        os.makedirs(dest, exist_ok=True)
        env0 = {}
        if os.environ.get("RAYTRACE_SCENES"):
            env0["ECCE_RAYTRACE_DUMP"] = dest
        logs = []
        try:
            out = os.path.join(folder, "shots")
            shutil.rmtree(out, ignore_errors=True)
            os.makedirs(out, exist_ok=True)
            for mol, smiles in (("ethene", "C=C"), ("benzene", "c1ccccc1")):
                script = os.path.join(folder, "look-" + mol)
                with open(script, "w") as h:
                    h.write(BONDS.format(out=out, name=mol, smiles=smiles))
                env = dict(env0, ECCE_BUILDER_SCRIPT=script)
                logs.append(apps.run(display, "builder", windowTimeout=240, settle=600,
                                     env=env).log or "")
            scene = os.path.join(folder, "look-homo")
            with open(scene, "w") as h:
                h.write(HOMO.format(out=out, name="homo"))
            env = dict(env0, ECCE_OPEN_PANEL="MOs", ECCE_VIEWER_SCENE=scene,
                       ECCE_VIEWER_SCENE_OUT=out, ECCE_VIEWER_SCENE_HOLD="5")
            logs.append(apps.run(display, "builder", args=("-context", urls["water"]),
                                 windowTimeout=240, settle=600, env=env).log or "")
            # The surface needs a calculation: ibuprofen replaces the water.
            script = os.path.join(folder, "look-ibuprofen")
            with open(script, "w") as h:
                h.write(SURFACE.format(out=out, name="ibuprofen",
                                       smiles="CC(C)Cc1ccc(cc1)C(C)C(=O)O"))
            env = dict(env0, ECCE_BUILDER_SCRIPT=script, ECCE_OPEN_PANEL="MOs",
                       ECCE_TEST_DIALOG_CLOSE="1")
            logs.append(apps.run(display, "builder", args=("-context", urls["edit"]),
                                 windowTimeout=240, settle=600, env=env).log or "")
            for f in os.listdir(out):
                if f.endswith(".png"):
                    shutil.copy(os.path.join(out, f), dest)
            print("pictures in %s: %s" % (dest, " ".join(sorted(os.listdir(dest)))))
            for log in logs:
                for l in log.splitlines():
                    if re.search(r"BUILDER: raytrace|FAIL|molsurface shown|BUILDER: smiles|BUILDER: delete", l):
                        print("   ", l.strip()[:300])
        finally:
            restore()
            os.environ.pop("ECCE_LOCAL_DATA", None)

    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "builder"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
