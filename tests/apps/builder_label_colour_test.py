#!/usr/bin/env python3
"""Residue labels follow the Foreground colour in every style (#1353).

A style coloured by residue has its own colour node whose label colours
stayed white, so on a white background residue labels vanished.  181L is
opened in the Builder, a residue-coloured style is made, the background is set
white (Foreground goes black) and then black (Foreground goes white); the
`labelcolors` script command prints the residue label colour of the main and
every style colour node, all of which must equal the Foreground colour."""
import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps       # noqa: E402
import fixture    # noqa: E402

STRUCTURE = os.path.join(HERE, "..", "fragreaders", "data", "181L.pdb")
SCRIPT = [
    "wait 2500", "style Cartoon", "wait 500",
    "background 1 1 1", "labelcolors",
    "background 0 0 0", "labelcolors",
    "quit",
]


def run(display):
    work = os.path.join(fixture.stateHome(), "builder-label-colour")
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    pdb = os.path.join(work, "181L.pdb")
    shutil.copy2(STRUCTURE, pdb)
    path = os.path.join(work, "label.script")
    with open(path, "w") as handle:
        handle.write("\n".join(SCRIPT) + "\n")
    try:
        auth = fixture.authFile(os.path.join(work, "auth.pipe"),
                                user=fixture.realUser())
        result = apps.run(display, "builder", args=("-pipe", auth, pdb),
                          windowTimeout=60, settle=90,
                          env={"ECCE_BUILDER_SCRIPT": path,
                               "ECCE_FEEDBACK_STDERR": "1",
                               "ECCE_TEST_DIALOG_CLOSE": "1"})
        return result.log or ""
    finally:
        shutil.rmtree(work, ignore_errors=True)


def problemsIn(log):
    problems = []
    rounds = re.findall(r"BUILDER: labelcolors(.*)", log)
    if len(rounds) != 2:
        return ["want 2 labelcolors lines, got %d" % len(rounds)]
    # White background: Foreground is black.  Black background: the viewer's
    # contrasting colour (green), which the main colour node holds.
    for i, line in enumerate(rounds):
        nodes = line.split()
        want = "0.00,0.00,0.00" if i == 0 else (nodes[0] if nodes else "")
        if i == 1 and want == "0.00,0.00,0.00":
            problems.append("Foreground did not change on a black background")
        if len(nodes) < 2:
            problems.append("only %d colour node, no residue-coloured style" % len(nodes))
        for n in nodes:
            if n != want:
                problems.append("residue label colour %s, Foreground is %s" % (n, want))
    print("%s  residue label colours %s" % ("FAIL" if problems else "PASS", rounds))
    return problems


def main():
    import isolate
    import xdisplay

    if not os.path.exists(os.path.join(apps.WRAPPERS, "ecce-builder")):
        print("SKIP: no ecce-builder under %s" % apps.WRAPPERS)
        return 77
    for var in ("ECCE_DATASERVER_PORT", "ECCE_BROKER_PORT"):
        os.environ.pop(var, None)
    os.environ["ECCE_REALUSER"] = fixture.USER
    settings = isolate.apply(apps.INSTALL)
    isolate.killLeftovers(settings["ECCE_REALUSERHOME"])
    os.environ["ECCE_NO_REAP"] = "1"

    with xdisplay.Display() as display:
        log = []
        apps.startServices(display, log)
        try:
            if not all(apps.serviceState(display).values()):
                print("FAIL  services did not come up: %s" % log)
                return 1
            fixture.ensureRealUserAccount()
            restore = fixture.settleUpgradeNotices()
            try:
                out = run(display)
                problems = problemsIn(out)
            finally:
                restore()
        finally:
            apps.stopServices(display)
    if problems:
        print("\n".join("      | " + l for l in out.splitlines()[-30:]))
        print("\n".join("      problem: " + p for p in problems))
        print("FAIL  builder label colour")
        return 1
    print("PASS  builder label colour")
    return 0


if __name__ == "__main__":
    sys.exit(main())
