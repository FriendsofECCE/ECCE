#!/usr/bin/env python3
"""The Organizer's Compare Docking window (#1373 part 2).

    tests/apps/dock_compare_window_test.py      own Xvfb, services, local data

Shipped docked examples are copied into one project and the window is opened
on it through the "dockcompare" test hook, which writes the grid as CSV and
the lines around it as <csv>.text.  The stored POSESCORE values are the
oracle for the numbers, so the window is checked against the results, not
against the library that fills it.  Sorting and the window control are driven
through the same calls a heading click and the spin control make.

Exit 77 (skip) without an install, Xvfb or the examples.
"""
import csv
import io
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)

import apps            # noqa: E402
import run_tests       # noqa: E402

#  The fixture of the command-line test, so the window and the command are
#  read from the same installed examples.  Appended, not prepended: tests/
#  launch has modules of its own with these names.
sys.path.append(os.path.join(ROOT, "tests", "launch"))
import dock_compare_test as cli   # noqa: E402

WINDOW = 1.5
WIDER = 3.0
failures = []


def check(ok, what, detail=""):
    print(("ok   " if ok else "FAIL ") + what + ("" if ok else "  " + str(detail)))
    if not ok:
        failures.append(what)
    return ok


def grid(path):
    """The written grid: the heading row and one dict per ligand."""
    with open(path, encoding="utf-8") as f:
        reader = csv.reader(io.StringIO(f.read()))
        rows = list(reader)
    head = rows[0] if rows else []
    return head, [dict(zip(head, r)) for r in rows[1:]]


def open_window(display, data, project, out, window, clicks="-", again=0):
    """Open the window; `clicks` is the headings clicked, in order."""
    work = os.path.dirname(out)
    cmds = os.path.join(work, "commands-%s" % os.path.basename(out))
    with open(cmds, "w") as h:
        h.write("dockcompare %s file://%s %s %s %s\n"
                % (out, project, window, clicks, again))
    return apps.run(display, "organizer", windowTimeout=60, settle=60,
                    env={"ECCE_TEST_ORGANIZER": cmds,
                         "ECCE_ORGANIZER_OPEN": "file://" + project,
                         "ECCE_LOCAL_DATA": data})


def run(display):
    work = tempfile.mkdtemp(prefix="ecce-dockcmp-")
    data = os.path.join(work, "same")
    mixed = os.path.join(work, "mixed")
    try:
        want = cli.scores(cli.ACHE)
        best = min(want)
        within = len([v for v in want if v <= best + WINDOW])
        wider = len([v for v in want if v <= best + WIDER])

        project = cli.install(data, {"huprine": cli.ACHE, "huprine-2": cli.ACHE},
                              measured=("huprine",))
        out = os.path.join(work, "same.csv")
        result = open_window(display, data, project, out, WINDOW)
        if result.crashed:
            check(False, "the Organizer ran", "CRASHED (%s)" % result.signalName)
            return
        if not check(os.path.exists(out), "the hook wrote the window's table",
                     (result.log or "")[-1500:]):
            return
        head, rows = grid(out)
        by = {r["Ligand"]: r for r in rows}
        check(sorted(by) == ["huprine", "huprine-2"], "one row per ligand", sorted(by))
        check(head[:4] == ["Ligand", "Best (kcal/mol)", "Within 1.5", "Poses"],
              "the window's width is named in the heading", head[:4])
        r = by.get("huprine", {})
        check(r.get("Best (kcal/mol)") == "%.2f" % best,
              "the best affinity is the best stored score", r.get("Best (kcal/mol)"))
        check(r.get("Within 1.5") == str(within) and r.get("Poses") == str(len(want)),
              "poses and the count within the window are the stored ones",
              (r.get("Within 1.5"), r.get("Poses"), within, len(want)))
        check(r.get("Spread") == "%.2f" % (max(want) - best),
              "spread is best to worst", r.get("Spread"))
        check(r.get("Residues of the best pose", "").split() and
              int(r.get("Contacts", "0")) > 0,
              "the best pose's contacts reach the grid", r.get("Residues of the best pose"))
        for key, value in cli.MEASURED.items():
            check(by.get("huprine", {}).get(key) == value,
                  "measured %s is a column of its own" % key, by.get("huprine", {}).get(key))
        check(by.get("huprine-2", {}).get(list(cli.MEASURED)[0], "") == "",
              "a member with no measured value leaves the cell empty")
        with open(out + ".text", encoding="utf-8") as f:
            text = f.read()
        check(cli.box_words(cli.ACHE) in text, "the shared search box is stated", text)
        check("triage, not" in text and "kcal/mol" in text,
              "the caveat and the units stand with the table", text)

        #  Two copies of one example score alike, so the order they come back
        #  in is settled by the name column: clicked twice, it reverses.
        out2 = os.path.join(work, "sorted.csv")
        open_window(display, data, project, out2, WINDOW, clicks="0,0", again=WIDER)
        head2, rows2 = grid(out2)
        check(head2[2] == "Within 3.0", "the re-read renames the window column", head2[2])
        check(rows2 and rows2[0].get("Within 3.0") == str(wider),
              "a wider window counts more poses", (rows2 or [{}])[0].get("Within 3.0"))
        check([r["Ligand"] for r in rows2] == ["huprine-2", "huprine"],
              "the order the reader chose survives the re-read",
              [r["Ligand"] for r in rows2])

        #  Two different receptors in one folder: the scores are not comparable
        #  and the window has to say so rather than rank them.
        project2 = cli.install(mixed, {"a-huprine": cli.ACHE, "b-xk263": cli.HIV})
        out3 = os.path.join(work, "mixed.csv")
        open_window(display, mixed, project2, out3, WINDOW)
        head3, rows3 = grid(out3)
        with open(out3 + ".text", encoding="utf-8") as f:
            text3 = f.read()
        check("do not share one" in text3,
              "a folder whose members used different boxes says so", text3)
        marked = [r["Ligand"] for r in rows3 if "a different box" in r.get("Note", "")]
        check(len(marked) == 1, "the odd member is the one marked", marked)
        best3 = [r["Ligand"] for r in rows3]
        check(best3 == sorted(best3, key=lambda n: float(
                  next(r for r in rows3 if r["Ligand"] == n)["Best (kcal/mol)"])),
              "the table opens with the best score first", best3)

        #  Here the two really differ, so the affinity heading has something to
        #  sort: clicked twice it puts the weakest first.
        out4 = os.path.join(work, "mixed-sorted.csv")
        open_window(display, mixed, project2, out4, WINDOW, clicks="1,1")
        rows4 = grid(out4)[1]
        check([r["Ligand"] for r in rows4] == list(reversed(best3)),
              "the affinity heading clicked twice reverses the ranking",
              [r["Ligand"] for r in rows4])
    finally:
        shutil.rmtree(work, ignore_errors=True)


def main():
    for stored in (cli.ACHE, cli.HIV):
        if not os.path.exists(os.path.join(stored, "Props", "POSESCORE")):
            print("no stored poses in %s" % stored)
            return 77

    def checkApp(display, name, results, verbose=False):
        run(display)
        if failures:
            results.fail("dockcompare",
                         "Compare Docking wrong: %s" % ", ".join(failures))
    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "organizer"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
