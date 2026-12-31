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
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps                   # noqa: E402
import orca_mo_test as base   # noqa: E402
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
    isolate.apply(apps.INSTALL)
    os.environ["ECCE_NO_REAP"] = "1"
    os.environ["GTK_THEME"] = "Adwaita"
    work = tempfile.mkdtemp(prefix="modiagram-one-match-",
                            dir=os.environ.get("ECCE_REALUSERHOME"))
    #  The fixture is a local calculation (.ecce-meta, no WebDAV state): the
    #  data server would serve it as a plain folder without an MO Diagram.
    data = os.path.join(work, "data")
    os.makedirs(os.path.join(data, "users", "local"))
    os.environ["ECCE_LOCAL_DATA"] = data
    failures = []

    def check(ok, what):
        print("%s %s" % ("ok   " if ok else "FAIL ", what))
        if not ok:
            failures.append(what)

    with xdisplay.Display() as display:
        subprocess.run([os.path.join(apps.INSTALL, "bin", "ecce-gateway-start")],
                       env=display.env(), timeout=180)
        try:
            url = base.makeCalc(data, NAME, source=CONH36)
            out = os.path.join(work, "run")
            dumpPath = os.path.join(work, "conh36.dump")
            result = base.runBuilder(display, url, out, "hold 3\n", panel="MO Diagram",
                                     extraEnv={"ECCE_MODIAGRAM_DUMP": dumpPath,
                                               "ECCE_MODIAGRAM_SHOWCORE": "0"})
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
            subprocess.run([os.path.join(apps.INSTALL, "bin", "ecce-gateway-stop")],
                           env=display.env(), timeout=60)
    if failures:
        print("work kept: %s" % work)
    else:
        shutil.rmtree(work, ignore_errors=True)
    print("FAILED: " + ", ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
