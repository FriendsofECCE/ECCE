#!/usr/bin/env python3
"""No calculated MO is named by two model levels (#1606).

    tests/apps/modiagram_one_match_test.py

[Co(NH3)6]3+ (ORCA, no symmetry labels, tests/fragorb/fixtures/conh36):
the spectrum's degenerate sets are grouped into levels, so a level's
ordinal and the number of its first MO differ above the core.  The model
diagram gives each calculated MO to one model level only (#1595), and a
calculated level shared out between model levels is named by the first MO
of each part.  Every model level of the centre column must name its
calculated orbitals by the first of them (the dump's orbitals= are
0-based), and two model levels must never carry the same calculated label
for different orbitals.

Same isolation as modiagram_merged_label_test.py.  Exit 77 (skip) without
an install or Xvfb.
"""
import os
import re
import shutil
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps                   # noqa: E402
import fixture                # noqa: E402
import isolate                # noqa: E402
import xdisplay               # noqa: E402

CONH36 = os.path.join(os.path.dirname(HERE), "fragorb", "fixtures", "conh36")
NAME = "conh36-one-match"


def centreMatches(dump):
    """[(level index, calcLabel, orbitals)] of the centre column's matched levels."""
    out, inCentre = [], False
    for line in dump.splitlines():
        if line.startswith("column "):
            inCentre = line.strip() == "column centre"
            continue
        if not inCentre:
            continue
        m = re.match(r"  level (\d+) .* calcLabel=(\S+) .* orbitals=\[([0-9,]*)\]", line)
        if m:
            orbs = tuple(int(x) for x in m.group(3).split(",") if x)
            out.append((int(m.group(1)), m.group(2), orbs))
    return out

def main():
    if not os.path.exists(os.path.join(apps.WRAPPERS, "ecce-builder")):
        print("SKIP: no ecce-builder under %s" % apps.WRAPPERS)
        return 77
    if not shutil.which("Xvfb"):
        print("SKIP: no Xvfb")
        return 77
    for var in ("ECCE_DATASERVER_PORT", "ECCE_BROKER_PORT"):
        os.environ.pop(var, None)
    os.environ["ECCE_REALUSER"] = fixture.USER
    settings = isolate.apply(apps.INSTALL)
    state = settings["ECCE_REALUSERHOME"]
    isolate.killLeftovers(state)
    os.environ["ECCE_NO_REAP"] = "1"
    os.environ["GTK_THEME"] = "Adwaita"
    work = tempfile.mkdtemp(prefix="modiagram-one-match-")
    failures = []

    def check(ok, what):
        print("%s %s" % ("ok   " if ok else "FAIL ", what))
        if not ok:
            failures.append(what)

    with xdisplay.Display() as display:
        log = []
        apps.startServices(display, log)
        if not all(apps.serviceState(display).values()):
            apps.stopServices(display)
            print("FAIL: services did not come up: %s" % log)
            return 1
        queues = os.path.join(state, ".ECCE", "Queues")
        os.makedirs(os.path.dirname(queues), exist_ok=True)
        if not os.path.exists(queues):
            open(queues, "w").close()
        fixture.ensureRealUserAccount()
        restore = fixture.settleUpgradeNotices()
        try:
            url, error = fixture.install(NAME, source_dir=CONH36)
            if error:
                print("FAIL: fixture install: %s" % error)
                return 1
            try:
                prefs = os.path.join(state, ".ECCE", "EcceGlobal")
                os.makedirs(os.path.dirname(prefs), exist_ok=True)
                if not os.path.exists(prefs) or "EcceQmMoDiagram" not in open(prefs).read():
                    with open(prefs, "a") as handle:
                        handle.write("EcceQmMoDiagram:\ttrue\n")
                authPath = os.path.join(state, "auth.pipe")
                fixture.authFile(authPath, port=int(settings["ECCE_DATASERVER_PORT"]))
                out = os.path.join(work, "run")
                os.makedirs(out, exist_ok=True)
                with open(os.path.join(out, "scene"), "w") as handle:
                    handle.write("hold 3\n")
                dumpPath = os.path.join(work, "conh36.dump")
                result = apps.run(display, "builder",
                                  args=("-pipe", authPath, "-context", url),
                                  windowTimeout=120, settle=90,
                                  env={"ECCE_OPEN_PANEL": "MO Diagram",
                                       "ECCE_VIEWER_SCENE": os.path.join(out, "scene"),
                                       "ECCE_VIEWER_SCENE_OUT": out,
                                       "ECCE_MODIAGRAM_DUMP": dumpPath,
                                       "ECCE_MODIAGRAM_SHOWCORE": "0",
                                       "ECCE_REALUSER": fixture.USER,
                                       "ECCE_TEST_DIALOG_CLOSE": "1",
                                       "ECCE_TRANSPARENCY_FALLBACK_MS": "0"})
                check(not result.crashed, "the Builder did not crash")
                dump = open(dumpPath).read() if os.path.exists(dumpPath) else ""
                check(dump != "", "the diagram was dumped")
                levels = centreMatches(dump)
                for lv in levels:
                    print("centre level %d calc=%s orbitals=%s" % lv)
                check(len(levels) > 0, "the model diagram matched centre levels to the calculation")
                byLabel = {}
                for idx, label, orbs in levels:
                    num = label.rstrip("*")
                    if num.isdigit() and orbs:
                        check(int(num) == min(orbs) + 1,
                              "centre level %d: calculated label %s is its first MO %d"
                              % (idx, label, min(orbs) + 1))
                    byLabel.setdefault(num, set()).add(orbs)
                for num, sets in sorted(byLabel.items()):
                    check(len(sets) == 1, "calculated label %s names one set of MOs, not %s"
                          % (num, sorted(sets)))
                seen = {}
                for idx, label, orbs in levels:
                    for r in orbs:
                        check(r not in seen or seen[r] == orbs,
                              "calculated MO %d is matched by one model level only (level %d)"
                              % (r + 1, idx))
                        seen.setdefault(r, orbs)
            finally:
                fixture.remove(NAME)
        finally:
            restore()
            apps.stopServices(display)
    if not failures:
        shutil.rmtree(work, ignore_errors=True)
    print("FAILED: " + ", ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
