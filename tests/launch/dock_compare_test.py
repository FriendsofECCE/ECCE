#!/usr/bin/env python3
"""The comparison view of a docking series (#1373 part 2).

`ecce-dock-compare` reads the finished docking calculations of one folder and
prints one row per ligand: best affinity, how many poses fall within a window
of it, what the best pose touches, and any measured value the batch table
carried.  The scores it lists are only comparable because the members share a
search box, so a member docked in a different box has to be marked rather than
listed quietly beside the others.

Local data only: shipped docked examples are copied into one folder, so the
poses, the box and the contacts are real stored results and the stored
POSESCORE file is the oracle for every number the table prints.

    tests/launch/dock_compare_test.py [--build build-cmake] [--keep]

Exit status 77 (CTest SKIP) without the built binary or the examples.
"""

import argparse
import json
import os
import re
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tests", "apps"))

import harness  # noqa: E402
from harness import say  # noqa: E402

DOCKING = os.path.join(REPO, "data", "client", "examples", "docking")
ACHE = os.path.join(DOCKING, "acetylcholinesterase-huprine", "stored", "ache_huprine")
HIV = os.path.join(DOCKING, "hiv-protease-cyclic-urea", "stored", "hiv_protease_xk263")
PROJECT_META = os.path.join(REPO, "tools", "screenshots", "data", "project.ecce-meta")
WINDOW = 1.5
#  As a user's own table can spell it: a quote inside a value, a column whose
#  value is not a number, and an object written over several lines.
MEASURED = {"IC50 (uM)": "0.42", "note": 'the 5" tube', "series": "A"}

failures = []


def check(ok, what, detail=""):
    say("  %s %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        failures.append(what)
        if detail:
            say("      %s" % detail)
    return ok


def scores(stored):
    """The stored POSESCORE values, in the file's own order: the oracle."""
    text = open(os.path.join(stored, "Props", "POSESCORE")).read()
    return [float(v) for v in re.findall(r"<step number=\"\d+\">([^<]+)</step>", text)]


def box(stored):
    """centre and size of the deck the example ran, as six numbers."""
    text = open(os.path.join(stored, "Inputs", "vina.vinain")).read()
    out = []
    for key in ("center_x", "center_y", "center_z", "size_x", "size_y", "size_z"):
        m = re.search(r"^%s\s*=\s*(\S+)" % key, text, re.M)
        out.append(float(m.group(1)) if m else None)
    return out


def box_words(stored):
    """The box line ecce-dock-compare prints for an example's own deck."""
    c = box(stored)
    def trim(v):
        t = ("%g" % v)
        return t
    return ("centre %.3f, %.3f, %.3f; size %s x %s x %s A"
            % (c[0], c[1], c[2], trim(c[3]), trim(c[4]), trim(c[5])))


def install(folder, calcs, measured=()):
    """A local data folder with one project holding {name: stored example}."""
    shutil.rmtree(folder, ignore_errors=True)
    project = os.path.join(folder, "users", "local", "qm")
    os.makedirs(project)
    shutil.copy(PROJECT_META, os.path.join(project, ".ecce-meta"))
    for name, source in calcs.items():
        shutil.copytree(source, os.path.join(project, name), symlinks=True)
        if name in measured:
            #  What Batch Add from SMILES stores on each member of a series.
            with open(os.path.join(project, name, ".ecce-meta"), "a") as h:
                #  json.dumps(indent=...) is what a pretty-printing writer
                #  leaves behind; the reader must survive the newlines too.
                one = json.dumps(MEASURED, indent=1).replace("\n", " ")
                #  A sidecar record escapes backslashes itself (FileEDSI esc()),
                #  so write what the store would hold, not the bare text.
                h.write(".\thttp://www.emsl.pnl.gov/ecce:qsar.measured\t\t%s\n"
                        % one.replace("\\", "\\\\"))
    return project


def compare(build, folder, *args):
    """ecce-dock-compare on the project of a local data folder, as JSON."""
    exe = harness.buildtree.exe(os.path.join(build, "ecce-dock-compare"))
    env = dict(os.environ)
    env["ECCE_LOCAL_DATA"] = folder
    env["ECCE_REALUSERHOME"] = folder
    env["ECCE_HOME"] = REPO
    project = os.path.join(folder, "users", "local", "qm")
    out = subprocess.run([exe] + list(args) + [project], env=env, timeout=300,
                         stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    return out.returncode, out.stdout.decode("utf-8", "replace")


def rowsOf(text):
    try:
        return json.loads(text)
    except ValueError:
        return None


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", help="the build tree (default: $ECCE_TEST_BUILD, else build-cmake)")
    ap.add_argument("--keep", action="store_true")
    args = ap.parse_args()
    build = harness.buildtree.find(args.build)
    if not os.path.exists(harness.buildtree.exe(os.path.join(build, "ecce-dock-compare"))):
        harness.buildtree.missing("ecce-dock-compare is not built")
    for stored in (ACHE, HIV):
        if not os.path.exists(os.path.join(stored, "Props", "POSESCORE")):
            harness.buildtree.missing("%s has no stored poses" % stored)

    work = os.path.join(build, "dock-compare-work")
    want = scores(ACHE)
    best = min(want)
    within = len([v for v in want if v <= best + WINDOW])

    say("--- one receptor, one box: two members of a series")
    folder = install(os.path.join(work, "same"),
                     {"huprine": ACHE, "huprine-2": ACHE}, measured=("huprine",))
    rc, out = compare(build, os.path.join(work, "same"), "--json",
                      "--window", str(WINDOW))
    rep = rowsOf(out)
    if not check(rc == 0 and rep is not None, "the comparison was printed", out[-400:]):
        return 1
    rows = {r["name"]: r for r in rep["ligands"]}
    check(sorted(rows) == ["huprine", "huprine-2"],
          "one row per docking calculation", sorted(rows))
    check(rep["box_shared"] is True, "the members share a search box")
    check(rep["box"] != "", "and the box is named: %s" % rep["box"])
    for name, row in sorted(rows.items()):
        check(row["poses"] == len(want),
              "%s: every stored pose is counted (%d)" % (name, len(want)))
        check(abs(row["best"] - best) < 0.005,
              "%s: the best affinity is the stored one (%.3f)" % (name, best),
              row["best"])
        check(row["within"] == within,
              "%s: %d pose(s) within %g kcal/mol of it" % (name, within, WINDOW),
              row["within"])
        check(row["same_box"] is True, "%s: docked in the shared box" % name)
        check(len(row["residues"]) > 0,
              "%s: the best pose's contacts are named" % name, row)
    if "huprine" in rows and "huprine-2" in rows:
        check(rows["huprine"]["residues"] == rows["huprine-2"]["residues"],
              "the same poses give the same contacts",
              (rows["huprine"]["residues"], rows["huprine-2"]["residues"]))
    check(rows.get("huprine", {}).get("measured") == MEASURED,
          "every measured value is kept, quote and all",
          rows.get("huprine", {}).get("measured"))
    check("measured" not in rows.get("huprine-2", {}),
          "and a member without one claims none")

    say("--- a member docked in another box is marked, not listed quietly")
    aBox, bBox = box(ACHE), box(HIV)
    check(aBox != bBox, "the two examples really were docked in different boxes",
          (aBox, bBox))
    install(os.path.join(work, "mixed"), {"huprine": ACHE, "xk263": HIV})
    rc, out = compare(build, os.path.join(work, "mixed"), "--json")
    rep = rowsOf(out)
    if check(rc == 0 and rep is not None, "the mixed folder was read", out[-400:]):
        rows = {r["name"]: r for r in rep["ligands"]}
        check(rep["box_shared"] is False, "the folder is reported as not comparable")
        marked = [n for n, r in rows.items() if not r["same_box"]]
        check(len(marked) == 1, "exactly one row is marked as another box", marked)
        check(rep["ligands"][0]["best"] <= rep["ligands"][-1]["best"],
              "and the rows are still best affinity first",
              [r["best"] for r in rep["ligands"]])

    say("--- the box is the one the members agree on, not the first one found")
    #  The odd member first: with the folder read in any order, two members
    #  that share a box are the series and the third is the outlier.
    install(os.path.join(work, "majority"),
            {"a-xk263": HIV, "huprine": ACHE, "huprine-2": ACHE})
    rc, out = compare(build, os.path.join(work, "majority"), "--json")
    rep = rowsOf(out)
    if check(rc == 0 and rep is not None, "the three-member folder was read", out[-400:]):
        rows = {r["name"]: r for r in rep["ligands"]}
        marked = sorted(n for n, r in rows.items() if not r["same_box"])
        check(marked == ["a-xk263"],
              "the single outlier is marked, not the two that agree", marked)
        check(rep["box"] == box_words(ACHE),
              "and the box named is the one they share", rep["box"])

    say("--- what the counts are about is stated, and nothing is guessed quietly")
    rc, out = compare(build, os.path.join(work, "same"), "--json")
    rep = rowsOf(out)
    if rep:
        row = rep["ligands"][0]
        check(row.get("contacts_judged") is True,
              "a pose that could be read is reported as judged", row.get("contacts_judged"))
        check(row.get("ligand_guessed") is False,
              "and its ligand came from the run, not from a guess",
              row.get("ligand_guessed"))

    say("--- the plain table says what the score is worth")
    rc, out = compare(build, os.path.join(work, "same"))
    check(rc == 0, "the text table was printed", out[-300:])
    check("triage" in out and "poorly" in out,
          "the Vina-score caveat is printed where the column is read", out[-300:])
    check(re.search(r"^huprine\s+-?\d+\.\d\d\s", out, re.M) is not None,
          "a ligand row carries its affinity", out[:400])
    check("counted on the residues listed" in out,
          "and the table says what the bond counts are over", out[-300:])

    rc, out = compare(build, os.path.join(work, "same"), "--csv")
    head = out.splitlines()[0] if out else ""
    check(rc == 0 and head.startswith("name,state,best_kcal_per_mol"),
          "the CSV has a header", head)
    check("IC50 (uM)" in head, "with a column per measured value", head)

    if not args.keep:
        shutil.rmtree(work, ignore_errors=True)
    say("%d check(s) failed" % len(failures) if failures else "all checks passed")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
