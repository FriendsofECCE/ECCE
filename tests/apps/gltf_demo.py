#!/usr/bin/env python3
"""Demo, not a test: ibuprofen exported as glTF (ball-and-stick, and with its
molecular surface) for a look in Blender.  Files go to $GLTF_KEEP."""
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps       # noqa: E402
import fixture    # noqa: E402
import run_tests  # noqa: E402
from ecceqm_builder_test import installLocal   # noqa: E402

CALCS = {"edit": os.path.join(HERE, "fixtures", "calc-water-opt")}
SCRIPT = """wait 3000
windowsize 1500 1050
background 1 1 1
select 1 2 3
key delete
wait 500
smiles CC(C)Cc1ccc(cc1)C(C)C(=O)O
wait 2000
style Ball And Stick
rotate 30
rotatex 20
viewall
wait 1000
gltf {out}/ibuprofen-bs.glb
molsurface show molecular
molsurface wait
wait 1000
gltf {out}/ibuprofen-surface.glb
quit
"""


def main():
    def checkApp(display, name, results, verbose=False):
        folder = os.path.join(fixture.stateDir(), "gltf-demo")
        urls = installLocal(folder, CALCS)
        meta = os.path.join(urls["edit"][len("file://"):], ".ecce-meta")
        with open(meta) as h:
            text = h.read()
        with open(meta, "w") as h:
            h.write(text.replace("ecce:state\t\tComplete", "ecce:state\t\tCreated"))
        os.environ["ECCE_LOCAL_DATA"] = folder
        restore = fixture.settleUpgradeNotices()
        dest = os.environ["GLTF_KEEP"]
        os.makedirs(dest, exist_ok=True)
        try:
            out = os.path.join(folder, "shots")
            shutil.rmtree(out, ignore_errors=True)
            os.makedirs(out, exist_ok=True)
            script = os.path.join(out, "demo")
            with open(script, "w") as h:
                h.write(SCRIPT.format(out=out))
            env = {"ECCE_BUILDER_SCRIPT": script, "ECCE_OPEN_PANEL": "MOs",
                   "ECCE_TEST_DIALOG_CLOSE": "1"}
            log = apps.run(display, "builder", args=("-context", urls["edit"]),
                           windowTimeout=240, settle=600, env=env).log or ""
            for f in os.listdir(out):
                if f.endswith(".glb"):
                    shutil.copy(os.path.join(out, f), dest)
            print("files in %s: %s" % (dest, " ".join(sorted(os.listdir(dest)))))
            for l in log.splitlines():
                if "gltf" in l.lower() or "molsurface" in l or "FAIL" in l:
                    print("   ", l.strip()[:200])
        finally:
            restore()
            os.environ.pop("ECCE_LOCAL_DATA", None)

    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "builder"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
