#!/usr/bin/env python3
"""The longest time the window stands still with a large result (#628):
importing outputs, and opening the results in the Viewer. ECCE_STALL_LOG
measures the pauses.

large_result_stalls_test.py [OUTPUT...]     (no argument: the largest example)
ECCE_STALLS_REPORT=FILE keeps the measured pauses with their calls."""
import gzip
import os
import shutil
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps       # noqa: E402
import checks     # noqa: E402
import organizer_stalls_test as stalls   # noqa: E402

check = checks.Checks(3, "large results")
SCAN = os.path.join(HERE, "..", "..", "data", "client", "examples", "computational",
                    "h2-dissociation", "orca-h2_ccsd_scan", "h2_ccsd_scan.out.gz")
GIVEN = []
COPIES = 4      # of the scan in one output: long enough to notice a pause
LIMIT = 2.5     # s; reading that output takes longer


def run(display, data, work):
    """Takes the place of organizer_stalls_test.run."""
    project = os.path.join(data, "users", "local", "big")
    os.makedirs(project)
    shutil.copy(stalls.PROJECT_META, os.path.join(project, ".ecce-meta"))
    with open(os.path.join(work, "commands"), "w"):
        pass
    outputs = []
    for given in GIVEN or [SCAN]:
        folder = os.path.join(work, "out%d" % len(outputs))
        os.makedirs(folder)
        name = os.path.basename(given)
        if name.endswith(".gz"):
            name = name[:-3]
            with gzip.open(given) as src, open(os.path.join(folder, name), "wb") as dst:
                dst.write(src.read() * (1 if GIVEN else COPIES))
        else:
            shutil.copy(given, folder)
        outputs.append(os.path.join(folder, name))
    org = stalls.Organizer(work)
    url = "file://" + project

    def inspect(_display):
        org.command("treechildren " + url)
        org.collect("start")
        for i, path in enumerate(outputs):
            size = " %s (%.0f MB)" % (os.path.basename(path), os.path.getsize(path) / 1e6)
            before = set(os.listdir(project))
            org.act("import" + size, "importfile %s %s" % (path, url), 4)
            made = sorted(set(os.listdir(project)) - before)
            check(org.answers["import" + size] == "done" and len(made) == 1,
                  "the output is imported", str(org.answers))
            check(org.worst("import" + size) <= LIMIT,
                  "the window answers within %.1f s during the import" % LIMIT,
                  "%.2f s" % org.worst("import" + size))
            if not made:
                continue
            # The store writes in its own process; the Viewer opens meanwhile.
            end = time.monotonic() + (600 if GIVEN else 0)
            meta = os.path.join(project, made[0], ".ecce-meta")
            while time.monotonic() < end and "ecce:state\tLoaded" not in \
                    open(meta).read().replace("ecce:state\t\t", "ecce:state\t"):
                time.sleep(1)
            org.collect("the results arrive" + size)
            org.act("open the Viewer" + size,
                    "start CalculationViewer %s/%s" % (url, made[0]), 15)
        org.table.append(["end", 0, []])

    env = {"ECCE_TEST_ORGANIZER": org.path("commands"),
           "ECCE_TEST_ORGANIZER_ANSWERS": org.path("answers"),
           "ECCE_STALL_LOG": org.path("stalls"), "ECCE_FEEDBACK_STDERR": "1"}
    result = apps.run(display, "organizer", windowTimeout=90, settle=1, env=env,
                      inspect=inspect)
    stalls.named(org.table)
    if os.environ.get("ECCE_STALLS_REPORT"):
        with open(os.environ["ECCE_STALLS_REPORT"], "w") as h:
            h.write(open(org.path("stalls")).read() + "\n" + (result.log or ""))
    for action, seconds, where in org.table:
        if seconds:
            print("  %6.2f s  %s" % (seconds, action))
            for w in where[:4]:
                print("            " + w[:400])
    check(not result.crashed and org.table and org.table[-1][0] == "end",
          "the Organizer ran to the end", (result.log or "")[-1500:])


if __name__ == "__main__":
    stalls.run, stalls.check = run, check
    sys.argv, GIVEN = sys.argv[:1], sys.argv[1:]
    sys.exit(stalls.main())
