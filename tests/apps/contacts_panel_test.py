#!/usr/bin/env python3
"""Contacts panel (#693), real Builder, headless.

    tests/apps/contacts_panel_test.py [--build build-cmake] [--keep]

The stored optimization of Na+ with six waters is opened. In the first and the
last frame the table must have the contacts scripts/ecce_contacts.py finds in
the coordinates of that frame; a selected row marks its two atoms and draws
one measure, which goes with the next choice; the CSV file has the rows and
units; the main columns fit the panel on a 1366 x 768 screen.
Exit status 77 (skip) without Xvfb or binaries.
"""

import argparse
import csv
import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tests", "launch"))
sys.path.insert(0, os.path.join(REPO, "scripts"))

import builder_overlay_test as bo  # noqa: E402
import ecce_contacts  # noqa: E402
import harness  # noqa: E402
from harness import say  # noqa: E402

check = bo.check
STORED = os.path.join(REPO, "data", "client", "examples", "test", "na-geometries",
                      "xtb-na_4_2", "stored", "na_4_2_xtb")


def frames():
    """Atoms of every step of the stored trace."""
    text = open(os.path.join(STORED, "Props", "GEOMTRACE")).read()
    els = [w.split("-")[1] for w in re.search(r'rowLabels="([^"]*)"', text)[1].split()]
    out = []
    for step in re.findall(r"<step[^>]*>(.*?)</step>", text, re.S):
        v = [float(x) for x in step.split()]
        out.append([(e,) + tuple(v[3 * i:3 * i + 3]) for i, e in enumerate(els)])
    return out


def expected(atoms):
    """(centre, partner, kind) -> distance, as the module has them."""
    lab = lambda i: "%s%d" % (atoms[i][0], i + 1)
    out = {}
    for s in ecce_contacts.shells(atoms):
        for f in s["fragments"]:
            for i, _, d in f["donors"]:
                out[lab(s["ion_index"]), lab(i), "coordination"] = d
    for b in ecce_contacts.hbonds(atoms):
        out[lab(b["donor"]), lab(b["acceptor"]), "hydrogen bond"] = b["dist_DA"]
    return out


def tables(text):
    """Every `contacts state`: (rows, measure, selected, main, list, table, note)."""
    out = []
    for m in re.finditer(r"BUILDER: contacts rows=(\d+) measure=(\d) selected=(\S*) "
                         r"main=(\d+) list=(\d+)\n(.*?)BUILDER: contacts note (.*?)\n"
                         r"BUILDER: contacts end", text, re.S):
        rows = [l.split("\t") for l in m[6].splitlines() if "\t" in l]
        out.append((int(m[1]), int(m[2]), m[3], int(m[4]), int(m[5]), rows, m[7]))
    return out


def same(rows, want):
    got = {(r[0], r[1], r[3]): float(r[2]) for r in rows[1:]}
    return set(got) == set(want) and all(abs(got[k] - want[k]) < 0.0021 for k in want)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", default=os.path.join(REPO, "build-cmake"))
    ap.add_argument("--keep", action="store_true")
    args = ap.parse_args()
    build = os.path.abspath(args.build)
    if not shutil.which("Xvfb", path=os.environ.get("PATH", "") + os.pathsep + "/usr/sbin"):
        harness.skip("Xvfb is not installed")
    harness.prerequisites(build, ())
    for exe in bo.GUI:
        if not os.access(os.path.join(build, exe), os.X_OK):
            harness.skip("%s is not built in %s" % (exe, build))
    if not os.path.isfile(os.path.join(STORED, "Props", "GEOMTRACE")):
        harness.skip("no stored copy %s (tools/examples/preparse.py)" % STORED)
    import xdisplay

    s = harness.Session(build, "contacts", {}, local=True, keep=args.keep)
    png = os.path.join(s.state, "png")
    os.makedirs(png, exist_ok=True)
    for exe in bo.GUI:
        harness.link(os.path.join(build, exe), os.path.join(s.home, "bin", exe))
    wrappers = os.path.join(s.state, "wrappers")
    shutil.rmtree(wrappers, ignore_errors=True)
    shutil.copytree(os.path.join(build, "wrappers"), wrappers)
    for entry in os.listdir(wrappers):
        os.chmod(os.path.join(wrappers, entry), 0o755)
    say("binaries: %s" % os.path.realpath(os.path.join(s.home, "bin", "builder")))

    display = None
    try:
        if not s.services(True):
            check(False, "services came up")
            return 1
        xdisplay.SCREEN = "1366x768x24"
        display = xdisplay.Display().__enter__()
        env = s.env({"DISPLAY": display.name, "GTK_THEME": "Adwaita",
                     "PATH": wrappers + os.pathsep + s.env()["PATH"]})
        project = os.path.join(s.localData(), "users", "local", "qm")
        os.makedirs(project, exist_ok=True)
        shutil.copy(bo.PROJECT_META, os.path.join(project, ".ecce-meta"))
        calc = os.path.join(project, "na_4_2_xtb")
        shutil.rmtree(calc, ignore_errors=True)
        shutil.copytree(STORED, calc, symlinks=True)

        out = os.path.join(s.state, "contacts.csv")
        lines = ["wait 5000", "panel Geometry Trace", "wait 1000", "panel Contacts",
                 "wait 1000", "gtframe 0", "wait 500", "contacts state",
                 "contacts row 1", "wait 500", "contacts state",
                 "gtframe last", "wait 1000", "contacts state", "contacts csv " + out,
                 "contacts metals", "wait 300", "contacts state",
                 "contacts atom 1", "wait 300", "contacts state",
                 "contacts atom 2", "wait 300", "contacts state", "quit"]
        text, _ = bo.runScript(s, display, env, wrappers,
                               ["-context", "file://" + calc + "/"], lines, png,
                               "contacts", {})
        got = tables(text)
        check(len(got) == 6, "six tables: %d" % len(got))
        if len(got) != 6:
            say(text[-2000:])
            return 1
        steps = frames()
        first, last = expected(steps[0]), expected(steps[-1])
        check(first != last and len(first) >= 4, "the two frames differ")
        check(same(got[0][5], first), "first frame: %s" % got[0][5][1:])
        check(got[0][1] == 0, "no measure before a row is selected")
        check("Distance (Å; D...A of a hydrogen bond)" in got[0][5][0],
              "the unit and D...A are in the header: %s" % got[0][5][0][2:3])
        pair = ",".join(re.sub(r"\D", "", got[0][5][1][k]) for k in (0, 1))
        check(got[1][1] == 1 and got[1][2] == pair,
              "the row marks its atoms and is measured: %s" % (got[1][1:3],))
        check(got[1][3] <= got[1][4], "main columns %d px in %d px" % got[1][3:5])
        check(same(got[2][5], last), "last frame: %s" % got[2][5][1:])
        check(got[2][1] == 1, "the measure stays from frame to frame")
        rows = list(csv.reader(open(out, encoding="utf-8")))
        check(rows == got[2][5], "the CSV file is the table")
        check(got[3][1] == 0 and {r[3] for r in got[3][5][1:]} == {"coordination"},
              "metal ions only, and the measure is gone")
        check(ecce_contacts.pattern_key(steps[-1]) in got[3][6], "note: " + got[3][6])
        check(same(got[4][5], {k: d for k, d in last.items() if "Na1" in k}),
              "the selected ion has its first shell")
        kinds = [r[3] for r in got[5][5][1:]]
        check(kinds.count("covalent bond") == 2 and "coordination" in kinds,
              "a water oxygen: two covalent neighbors and the ion: %s" % kinds)
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()
    failures = bo.failures
    say("FAILED: " + "; ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
