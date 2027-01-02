#!/usr/bin/env python3
"""
Pictures for judging the ray tracer's looks by eye, not a ctest test:
ibuprofen space-filling (CPK), ibuprofen ball-and-stick turned out of the
screen plane, ibuprofen with its molecular surface (opaque), the water HOMO
turned by 50 degrees and benzene tilted by 50 degrees.  Each comes as the viewer draws it
(<name>-viewer.png, at twice the view's size), as a POV-Ray scene from the
Builder's export (<name>-pov.pov, for a POV-Ray picture to compare with)
and ray-traced at 1200 x 900 in the default look (<name>-ours.png, to compare
with POV-Ray's picture of the .pov), soft and publication (<name>-<look>.png).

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
LOOKS = """saveimage {out}/{name}-viewer.png 2 white
povray {name}-pov
raytrace {out}/{name}-ours.png 1200 900 white
raytrace {out}/{name}-soft.png 1200 900 soft white
raytrace {out}/{name}-publication.png 1200 900 publication white
"""
BENZENE = """wait 3000
windowsize 1500 1050
background 1 1 1
smiles c1ccccc1
wait 1500
style Ball And Stick
menu Options|Show Bond Orders Used by Clean
rotatex 50
viewall
wait 1000
""" + LOOKS.format(out="{out}", name="benzene") + "quit\n"
HOMO = """windowsize 1500 1050
background 1 1 1
moselect 5
mopanel compute
hold 2
rotate 50
viewall
""" + LOOKS.format(out="{out}", name="homo")
IBUPROFEN = """wait 3000
windowsize 1500 1050
background 1 1 1
select 1 2 3
key delete
wait 500
smiles CC(C)Cc1ccc(cc1)C(C)C(=O)O
wait 2000
style CPK
rotate 30
rotatex 20
viewall
wait 1000
""" + LOOKS.format(out="{out}", name="ibucpk") + """style Ball And Stick
wait 1000
""" + LOOKS.format(out="{out}", name="ibubs") + """molsurface show molecular
molsurface wait
molsurface clear 0
molsurface state
wait 1000
""" + LOOKS.format(out="{out}", name="ibusurf") + "quit\n"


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
            script = os.path.join(out, "look-benzene")
            with open(script, "w") as h:
                h.write(BENZENE.format(out=out))
            env = dict(env0, ECCE_BUILDER_SCRIPT=script)
            logs.append(apps.run(display, "builder", windowTimeout=240, settle=600,
                                 env=env).log or "")
            scene = os.path.join(out, "look-homo")
            with open(scene, "w") as h:
                h.write(HOMO.format(out=out))
            env = dict(env0, ECCE_OPEN_PANEL="MOs", ECCE_VIEWER_SCENE=scene,
                       ECCE_VIEWER_SCENE_OUT=out, ECCE_VIEWER_SCENE_HOLD="5")
            logs.append(apps.run(display, "builder", args=("-context", urls["water"]),
                                 windowTimeout=240, settle=600, env=env).log or "")
            # The surface needs a calculation: ibuprofen replaces the water.
            script = os.path.join(out, "look-ibuprofen")
            with open(script, "w") as h:
                h.write(IBUPROFEN.format(out=out))
            env = dict(env0, ECCE_BUILDER_SCRIPT=script, ECCE_OPEN_PANEL="MOs",
                       ECCE_TEST_DIALOG_CLOSE="1")
            logs.append(apps.run(display, "builder", args=("-context", urls["edit"]),
                                 windowTimeout=240, settle=600, env=env).log or "")
            for f in os.listdir(out):
                if f.endswith(".png") or f.endswith(".pov"):
                    shutil.copy(os.path.join(out, f), dest)
            print("pictures in %s: %s" % (dest, " ".join(sorted(os.listdir(dest)))))
            for log in logs:
                for l in log.splitlines():
                    if re.search(r"BUILDER: raytrace|FAIL|molsurface shown|BUILDER: smiles|BUILDER: delete|povray", l):
                        print("   ", l.strip()[:300])
        finally:
            restore()
            os.environ.pop("ECCE_LOCAL_DATA", None)

    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "builder"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
