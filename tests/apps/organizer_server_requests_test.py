#!/usr/bin/env python3
"""How many requests the Organizer sends to the data server to show a folder
(#675): on a central server each one costs a round trip.

    tests/apps/organizer_server_requests_test.py [N]

A folder of N (320) copies of a stored calculation on a data server of its own
is selected, once with one calculation and once with N, and the server's log
tells how many requests each calculation added.  The table must show the same
values as the calculation has.  The table must not wait for the energies: of
the requests, only a fixed few may come before it is shown.

Same installed tree and isolation as run_tests.py (ECCE_TEST_HOME). Exit 77
(skip) without an install, a data server or Xvfb.
"""
import collections
import csv
import os
import re
import shutil
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps        # noqa: E402
import fixture     # noqa: E402
import run_tests   # noqa: E402

#  More than 300: such a folder was once asked for calculation by calculation.
N = 320
CALC = os.path.join(HERE, "fixtures", "calc-water-vib")
#  Requests one more calculation in the folder may add: its energy, no more.
LIMIT = float(os.environ.get("ECCE_REQUESTS_LIMIT", "1.2"))
#  Requests before the table of N calculations is shown.
FIRST = int(os.environ.get("ECCE_FIRST_REQUESTS_LIMIT", "10"))
failures = []


def accessLog():
    return os.path.join(fixture.stateDir(), "logs", "access_log")


def folder(display, work, count):
    """(requests by kind, seconds, table rows, requests before the table was
    shown) of opening `count` copies."""
    user = fixture.realUser()
    name = "requests-%d" % count
    project = os.path.join(fixture.stateDir(), "htdocs", "Ecce", "users",
                           user, name)
    shutil.rmtree(project, ignore_errors=True)
    os.makedirs(project)
    for i in range(count):
        shutil.copytree(CALC, os.path.join(project, "calc%03d" % i),
                        symlinks=True)
    url = "http://localhost:%d/Ecce/users/%s/%s" % (
        fixture.dataserverPort(), user, name)
    script = os.path.join(work, "commands")
    with open(script, "w") as handle:
        handle.write("foldertable %s\n" % url)
    snapshot = os.path.join(work, "table-%d.tsv" % count)
    auth = fixture.authFile(
        os.path.join(fixture.stateHome(), ".ECCE", "auth.pipe"), user=user)
    start = os.path.getsize(accessLog())

    def ready():
        # The tree fills after the table: what it asks for counts as well.
        if (not os.path.exists(snapshot) or
                time.time() - os.path.getmtime(snapshot) < 8):
            return False
        # The table of the folder above is written there first.
        with open(snapshot) as handle:
            shown = [row for row in csv.DictReader(handle, delimiter="\t")
                     if "calc" in (row.get("Name") or "")]
        # The energies follow the table.
        return len(shown) == count and all(r["Total energy"] for r in shown)

    try:
        result = apps.run(display, "organizer", windowTimeout=60, settle=120,
                          ready=ready,
                          args=("-pipe", auth),
                          env={"ECCE_TEST_ORGANIZER": script,
                               "ECCE_TEST_ORGANIZER_NOLAUNCH": "1",
                               "ECCE_TEST_ORGANIZER_TIMING": "1",
                               "ECCE_TEST_ORGANIZER_TABLE_SNAPSHOT": snapshot})
    finally:
        shutil.rmtree(project, ignore_errors=True)
    log = result.log or ""
    for line in log.splitlines():
        if "-profile " in line:
            print("      " + line)
    found = re.search(r"foldertable .*?: ok rows=(\d+) seconds=([\d.]+)", log)
    if result.crashed or not found or int(found.group(1)) != count:
        failures.append("folder of %d not shown" % count)
        print(run_tests._tail(log, 25))
        return None
    kinds = collections.Counter()
    with open(accessLog()) as handle:
        handle.seek(start)
        for line in handle:
            m = re.search(r'"(\S+) (\S+) [^"]*" (\d+)', line)
            if m and "/%s" % name in m.group(2):
                below = m.group(2).split("/%s" % name, 1)[1]
                below = re.sub(r"^/calc\d+", "/CALC", below)
                kinds["%s %s %s" % (m.group(1), below or "/", m.group(3))] += 1
    with open(snapshot) as handle:
        rows = list(csv.DictReader(handle, delimiter="\t"))
    # A program that does not count them has read everything before.
    first = re.search(r"table-profile rows=%d .*requests=(\d+)" % count, log)
    before = int(first.group(1)) if first else sum(kinds.values())
    return kinds, float(found.group(2)), rows, before


def case(display, results):
    work = tempfile.mkdtemp(prefix="orgreq-", dir=fixture.stateHome())
    try:
        one = folder(display, work, 1)
        many = folder(display, work, N)
    finally:
        shutil.rmtree(work, ignore_errors=True)
    results.checks += 1
    if one and many:
        more = many[0] - one[0]
        each = sum(more.values()) / float(N - 1)
        print("      %d calculations: %d requests, %.2f s; 1: %d; each adds %.1f"
              % (N, sum(many[0].values()), many[1], sum(one[0].values()), each))
        for kind, count in more.most_common(25):
            print("      %5d  %s" % (count, kind))
        if each > LIMIT:
            failures.append("%.1f requests per calculation (limit %g)"
                            % (each, LIMIT))
        print("      %d of them before the table is shown" % many[3])
        if many[3] > FIRST:
            failures.append("the table waits for %d requests (limit %d)"
                            % (many[3], FIRST))
        values = dict(one[2][0], Name="")
        print("      %s" % values)
        for key, value in {"Formula": "H2O", "State": "Complete",
                           "Total energy": "\u221276.276327"}.items():
            if values.get(key) != value:
                failures.append("%s shows %r" % (key, values.get(key)))
        if any(dict(row, Name="") != values for row in many[2]):
            failures.append("rows of equal calculations differ")
    if failures:
        results.fail("folder on a data server", "; ".join(failures))


def main():
    global N
    if len(sys.argv) > 1 and sys.argv[1].isdigit():
        N = int(sys.argv.pop(1))
    run_tests.checkApp = lambda display, name, results, verbose=False: \
        case(display, results)
    sys.argv = [sys.argv[0], "--app", "organizer"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
