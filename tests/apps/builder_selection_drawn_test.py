#!/usr/bin/env python3
"""Every way a Builder script selects atoms must show them in the view (#1359).

The view draws the Open Inventor selection, not m_atomHighLight; the
`selection` hook reports both (atoms= and drawn=), and they must agree.
"select_within" goes through a command that publishes SelectionChanged and
is the control."""
import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps       # noqa: E402
import fixture    # noqa: E402

STRUCTURE = os.path.join(HERE, "fixtures", "select-within-waters.car")
#  (script line, atoms selected after it, whether the line must be refused)
#  A refused line keeps the selection it found; the Builder must go on.
STEPS = [
    ("select 1", 1, False),
    ("select_within 3.0", 4, False),
    ("selectelem O", 1, False),
    ("addelem H", 2, False),
    ("selectatoms 1-3", 3, False),
    ("selectoverlay 4 5", 2, False),
    ("select 99", 2, True),
    ("select x", 2, True),
    ("selectoverlay 1 99", 2, True),
    ("selectoverlay 1 0", 2, True),
    ("constraints select 1 abc", 2, True),
    ("select 0", 0, False),
]
SCRIPT = ["wait 2000", "expect atoms 9"]
for line, _, _ in STEPS:
    SCRIPT += [line, "selection"]
SCRIPT.append("quit")


def run(display):
    work = os.path.join(fixture.stateHome(), "builder-selection-drawn")
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    path = os.path.join(work, "select.script")
    with open(path, "w") as handle:
        handle.write("\n".join(SCRIPT) + "\n")
    try:
        #  A private state directory has no saved login: without -pipe the
        #  builder stops at the "ECCE Authentication" dialog.
        auth = fixture.authFile(os.path.join(work, "auth.pipe"),
                                user=fixture.realUser())
        result = apps.run(display, "builder", args=("-pipe", auth, STRUCTURE),
                          windowTimeout=60, settle=90,
                          env={"ECCE_BUILDER_SCRIPT": path,
                               "ECCE_FEEDBACK_STDERR": "1"})
        if "BUILDER:" not in (result.log or ""):
            print("builder: windows=%s rc=%s crashed=%s note=%s"
                  % (result.windows, result.returncode, result.crashed,
                     result.note))
        return result.log or ""
    finally:
        shutil.rmtree(work, ignore_errors=True)


def problemsIn(log):
    problems = []
    refused = [line for line, _, bad in STEPS if bad]
    for line in log.splitlines():
        if "ECCE_BUILDER_SCRIPT" in line and "FAIL" in line:
            if not any("ECCE_BUILDER_SCRIPT: %s:" % r in line for r in refused):
                problems.append(line.strip())
    for r in refused:
        if not re.search(r"ECCE_BUILDER_SCRIPT: %s: FAIL" % re.escape(r), log):
            problems.append("%s: not refused" % r)
    found = re.findall(r"BUILDER: selection atoms=(\d+) bonds=\d+ drawn=(\d+)", log)
    if len(found) != len(STEPS):
        problems.append("%d selection reports, want %d" % (len(found), len(STEPS)))
    for (line, want, _), (atoms, drawn) in zip(STEPS, found):
        if int(atoms) != want or int(drawn) != want:
            problems.append("%s: atoms=%s drawn=%s, want %d" % (line, atoms, drawn, want))
    print("%s  selection drawn: %s" % ("FAIL" if problems else "PASS",
                                       ", ".join("/".join(f) for f in found)))
    return problems


def check(display, results):
    results.checks += 1
    problems = problemsIn(run(display))
    if problems:
        results.fail("builder-selection-drawn", "; ".join(problems))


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
        print("\n".join("      | " + l for l in out.splitlines()[-25:]))
        print("FAIL  builder selection drawn")
        return 1
    print("PASS  builder selection drawn")
    return 0


if __name__ == "__main__":
    sys.exit(main())
