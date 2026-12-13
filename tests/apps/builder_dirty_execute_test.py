#!/usr/bin/env python3
"""The Builder's modified flag follows a successful edit (#1305), not each
command's own GeomChange/ResidueChange/LatticeChange.  On 181L opened as a
file:

  * select 1 and Select Within (undoable, no structure change) leave it clean,
    and so does undoing them;
  * `silentedit`, an undoable edit that publishes nothing, marks it modified;
  * after a Save clears the flag, undo and redo of that edit mark it again.
"""
import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps       # noqa: E402
import fixture    # noqa: E402

STRUCTURE = os.path.join(HERE, "..", "fragreaders", "data", "181L.pdb")
# One savestate per question, in this order.
EXPECTED = [("opened", 0), ("select + select within", 0), ("undo of the selection", 0),
            ("silent edit", 1), ("undo of the edit", 1), ("redo of the edit", 1)]
SCRIPT = [
    "wait 2500", "savestate",
    "select 1", "select_within 3", "wait 500", "savestate",
    "undo", "wait 500", "savestate",
    "silentedit", "wait 500", "savestate",
    "markclean", "undo", "wait 500", "savestate",
    "markclean", "redo", "wait 500", "savestate",
    "quit",
]


def run(display):
    work = os.path.join(fixture.stateHome(), "builder-dirty-execute")
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    pdb = os.path.join(work, "181L.pdb")
    shutil.copy2(STRUCTURE, pdb)
    path = os.path.join(work, "dirty.script")
    with open(path, "w") as handle:
        handle.write("\n".join(SCRIPT) + "\n")
    try:
        auth = fixture.authFile(os.path.join(work, "auth.pipe"),
                                user=fixture.realUser())
        result = apps.run(display, "builder", args=("-pipe", auth, pdb),
                          windowTimeout=60, settle=240,
                          env={"ECCE_BUILDER_SCRIPT": path,
                               "ECCE_FEEDBACK_STDERR": "1",
                               "ECCE_TEST_DIALOG_CLOSE": "1"})
        return result.log or ""
    finally:
        shutil.rmtree(work, ignore_errors=True)


def problemsIn(log):
    problems = []
    for line in log.splitlines():
        if "ECCE_BUILDER_SCRIPT" in line and "FAIL" in line:
            problems.append(line.strip())
    got = [int(n) for n in re.findall(r"BUILDER: dirty=(\d)", log)]
    if len(got) != len(EXPECTED):
        problems.append("%d savestate lines, want %d" % (len(got), len(EXPECTED)))
        return problems
    for (what, want), have in zip(EXPECTED, got):
        if have != want:
            problems.append("%s: dirty=%d, want %d" % (what, have, want))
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
        #  Last, so the reasons survive when only the tail is kept.
        print("\n".join("      problem: " + p for p in problems))
        print("FAIL  builder dirty on execute")
        return 1
    print("PASS  builder dirty on execute")
    return 0


if __name__ == "__main__":
    sys.exit(main())
