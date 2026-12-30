#!/usr/bin/env python3
"""The MOs panel's composition box gives each atom's whole share first.

HF from the General Chemistry diatomics example, MO 3 picked in the panel
(Builder script "list MOs", "mopick 3", "mostate"): the box reads
"By atom: F.. 80.8%  H.. 19.2%" (+-0.1) on its own line, before the "By shell"
line.  The shells alone fall short of an atom's share because small parts
are gathered under "other".

Same installed tree and isolation as atom_numbers_test.py.  Exit 77 (skip)
without them.
"""

import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)

import apps       # noqa: E402
import fixture    # noqa: E402
import run_tests  # noqa: E402
from ecceqm_builder_test import installLocal   # noqa: E402
from densityprofile_pick_test import stored   # noqa: E402

CALCS = {"hf": stored("genchem/molecular-orbitals-of-diatomics", "ecceqm-HF")}
SCENE = """wait 4000
list MOs
wait 3000
mopick 3
wait 3000
mostate
hold 1
"""
WANT = {"F": 80.8, "H": 19.2}


def check(log):
    m = re.search(r"^compfull (.*)$", log, re.M)
    if not m:
        return ["no compfull line (the composition box text) in the log"]
    lines = m.group(1).split("\\n")
    atom = [i for i, l in enumerate(lines) if l.startswith("By atom")]
    shell = [i for i, l in enumerate(lines) if l.startswith("By shell")]
    if not atom:
        return ["no By atom line in the composition box: %r" % lines]
    p = []
    if not shell or atom[0] > shell[0]:
        p.append("By atom is not before By shell: %r" % lines)
    shares = re.findall(r"\b([A-Z][a-z]?)\d*\s+(-?\d+\.\d)\s*%", lines[atom[0]])
    got = {s: float(v) for s, v in shares}
    for sym, want in WANT.items():
        if sym not in got or abs(got[sym] - want) > 0.1:
            p.append("%s share is %s, expected %.1f (%r)" % (sym, got.get(sym), want, lines[atom[0]]))
    return p


def main():
    def checkApp(display, name, results, verbose=False):
        folder = os.path.join(fixture.stateDir(), "byatom-localdata")
        urls = installLocal(folder, CALCS)
        os.environ["ECCE_LOCAL_DATA"] = folder
        restore = fixture.settleUpgradeNotices()
        try:
            scene = os.path.join(folder, "scene")
            with open(scene, "w") as h:
                h.write(SCENE)
            out = os.path.join(folder, "shots")
            os.makedirs(out, exist_ok=True)
            result = apps.run(display, "builder", args=("-context", urls["hf"]),
                              windowTimeout=240, settle=300,
                              env={"ECCE_PANEL_FULLSCREEN": "1",
                                   "ECCE_VIEWER_SCENE": scene,
                                   "ECCE_VIEWER_SCENE_OUT": out})
            problems = check(result.log or "")
            print("%s  MO by atom%s" % ("ok  " if not problems else "FAIL",
                                        "" if not problems else ": " + "; ".join(problems)))
            if problems:
                results.fail("mo_by_atom", "; ".join(problems))
        finally:
            restore()
            os.environ.pop("ECCE_LOCAL_DATA", None)

    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "builder"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
