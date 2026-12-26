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
import json
import os
import re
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
#  What the Measured page is for: a series whose members really differ.  The
#  examples ship one score each, so a copy's stored scores are shifted to make
#  a series out of them; everything else about the copy stays the example's.
SHIFTS = {"lig-a": 0.0, "lig-b": 1.7, "lig-c": -2.4, "lig-d": 0.9,
          "lig-e": 2.2, "lig-f": -1.1}
#  lig-d has no measured record at all; the last two have a value that is not
#  a number, which is a different thing and has to be said differently.
VALUES = {"lig-a": "0.42", "lig-b": "3.10", "lig-c": "0.08"}
NOT_NUMBERS = {"lig-e": "> 100", "lig-f": "nan"}
failures = []


def shift_scores(calc, by):
    """Move every stored pose score of a copied example by `by` kcal/mol."""
    path = os.path.join(calc, "Props", "POSESCORE")
    text = open(path).read()
    moved = re.sub(r">(-?\d+\.?\d*)<",
                   lambda m: ">%.3f<" % (float(m.group(1)) + by), text)
    open(path, "w").write(moved)


def measured_meta(calc, value):
    with open(os.path.join(calc, ".ecce-meta"), "a") as h:
        one = json.dumps({"IC50 (uM)": value, "series": "A"})
        h.write(".\thttp://www.emsl.pnl.gov/ecce:qsar.measured\t\t%s\n"
                % one.replace("\\", "\\\\"))


def spearman(pairs):
    """Rank agreement, ties averaged: the oracle for what the window says."""
    def ranks(values):
        order = sorted(range(len(values)), key=lambda i: values[i])
        out = [0.0] * len(values)
        i = 0
        while i < len(order):
            j = i
            while j + 1 < len(order) and values[order[j + 1]] == values[order[i]]:
                j += 1
            for k in range(i, j + 1):
                out[order[k]] = (i + j) / 2.0 + 1
            i = j + 1
        return out
    rx = ranks([p[0] for p in pairs])
    ry = ranks([p[1] for p in pairs])
    n = float(len(pairs))
    mx, my = sum(rx) / n, sum(ry) / n
    sxy = sum((a - mx) * (b - my) for a, b in zip(rx, ry))
    sxx = sum((a - mx) ** 2 for a in rx)
    syy = sum((b - my) ** 2 for b in ry)
    return sxy / ((sxx * syy) ** 0.5)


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


def open_window(display, data, project, out, window, clicks="-", again=0,
                measured="-"):
    """Open the window; `clicks` is the headings clicked, in order."""
    work = os.path.dirname(out)
    cmds = os.path.join(work, "commands-%s" % os.path.basename(out))
    with open(cmds, "w") as h:
        h.write("dockcompare %s file://%s %s %s %s %s\n"
                % (out, project, window, clicks, again, measured))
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
        #  The Measured page: the series against what was measured for it.
        series = os.path.join(work, "series")
        project3 = cli.install(series, dict((n, cli.ACHE) for n in SHIFTS))
        for name, by in SHIFTS.items():
            shift_scores(os.path.join(project3, name), by)
            if name in VALUES:
                measured_meta(os.path.join(project3, name), VALUES[name])
            elif name in NOT_NUMBERS:
                measured_meta(os.path.join(project3, name), NOT_NUMBERS[name])
        #  One member of another receptor: a different box, so not a point.
        shutil.copytree(cli.HIV, os.path.join(project3, "lig-other"), symlinks=True)
        measured_meta(os.path.join(project3, "lig-other"), "1.00")
        out5 = os.path.join(work, "series.csv")
        open_window(display, series, project3, out5, WINDOW, measured="IC50 (uM)")
        if not check(os.path.exists(out5 + ".plot"), "the hook wrote the plot",
                     (result.log or "")[-800:]):
            return
        with open(out5 + ".plottable", encoding="utf-8") as f:
            can = [line.strip() for line in f if line.strip()]
        check(can == ["IC50 (uM)"],
              "only a column of numbers can be plotted", can)
        with open(out5 + ".plot", encoding="utf-8") as f:
            lines = [line.strip() for line in f if line.strip()]
        check(lines and lines[0] == "IC50 (uM)", "the column asked for is the one plotted",
              lines[:1])
        pairs = {}
        for line in lines[1:]:
            name, x, y = line.rsplit(",", 2)
            pairs[name] = (float(x), float(y))
        check(sorted(pairs) == sorted(VALUES),
              "a point for every ligand with a score and a value", sorted(pairs))
        for name, value in VALUES.items():
            best = min(cli.scores(cli.ACHE)) + SHIFTS[name]
            check(name in pairs and abs(pairs[name][0] - best) < 5e-3 and
                  abs(pairs[name][1] - float(value)) < 1e-9,
                  "%s is plotted at its own score and value" % name, pairs.get(name))
        with open(out5 + ".stats", encoding="utf-8") as f:
            stats = f.read().strip()
        want = spearman(list(pairs.values()))
        check(("%+.2f" % want) in stats,
              "the rank agreement is Spearman's over the points plotted",
              (stats, "%+.2f" % want))
        check("1 with no value" in stats and "different box" in stats,
              "who was left out, and why, is said with the number", stats)
        #  "> 100" and "nan" are values; they are not numbers.  Saying the
        #  ligand had no value would state something the table does not, and
        #  a "nan" must never reach the ranking.
        check("2 whose value is not a number" in stats,
              "a value that is not a number is counted as its own kind", stats)
        check(not any(name in pairs for name in NOT_NUMBERS),
              "neither is plotted", sorted(pairs))
        check("means little" in stats,
              "three ligands are too few to read a correlation from", stats)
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
