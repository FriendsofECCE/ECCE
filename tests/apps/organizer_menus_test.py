#!/usr/bin/env python3
"""Organizer menus and project table (#805), headless.

The ECCE_TEST_ORGANIZER hook "menulabels URL" lists the right-click menu of
an item: a calculation has Duplicate, Duplicate with Final Geometry, the
Follow-up Calculations, Run Control, Workflow and Move or Copy entries, Rename
and Delete (exact paths, at most ten at the top, tree and table alike) and no
tool list, Checks, Rank, Exclude or New Series items; a folder offers Compare
Energies.  "tablecolumns" and "tableenergies" give
the project table's headings (no Viewed, Size or separate Application; one
Type; a Total energy column) and its Total energy cells.  Exit 77 (skip)
without an install or Xvfb.
"""
import os
import re
import shutil
import sys
import tempfile
import time
import xml.etree.ElementTree as ET

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps       # noqa: E402
import fixture    # noqa: E402
import menu_shape # noqa: E402
import run_tests  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(HERE))
PROJECT_META = os.path.join(ROOT, "tools", "screenshots", "data", "project.ecce-meta")
SRC = os.path.join(fixture.FIXTURES, "calc-water-opt")
failures = []


def check(ok, what, detail=""):
    print("%s %s%s" % ("ok   " if ok else "FAIL ", what,
                       ("\n      " + str(detail)) if (detail and not ok) else ""))
    if not ok:
        failures.append(what)
    return ok


def run(display):
    data = tempfile.mkdtemp(prefix="ecce-menus-data-")
    work = tempfile.mkdtemp(prefix="ecce-menus-")
    try:
        project = os.path.join(data, "users", "local", "menus")
        os.makedirs(project)
        shutil.copy(PROJECT_META, os.path.join(project, ".ecce-meta"))
        calc = os.path.join(project, "water")
        shutil.copytree(SRC, calc, symlinks=True)
        energy_file = os.path.join(calc, "Props", "TE")
        stored_energy = float(ET.parse(energy_file).getroot().text)
        # Re-parse must replace a result already read into the Organizer cache.
        ET.ElementTree(ET.fromstring(
            '<value name="TE" units="Hartree">-9.0</value>')).write(energy_file)
        initial_energy = float(ET.parse(energy_file).getroot().text)
        for name, energy in (("deep", -100.0), ("positive", 10.0), ("small", 2.0),
                             ("empty_a", None), ("empty_b", None)):
            d = os.path.join(project, name)
            shutil.copytree(SRC, d, symlinks=True)
            if energy is None:
                shutil.rmtree(os.path.join(d, "Props"))
                os.makedirs(os.path.join(d, "Props"))
            else:
                ET.ElementTree(ET.fromstring(
                    '<value name="TE" units="Hartree">%s</value>' % energy
                )).write(os.path.join(d, "Props", "TE"))
        u = "file://" + calc
        cmds = os.path.join(work, "commands")
        shots = os.environ.get("ECCE_SHOTS805", "")
        with open(cmds, "w") as h:
            h.write("menulabels %s\n" % u)
            h.write("treecontextmenu %s\n" % u)
            h.write("menulabels file://%s\n" % project)
            h.write("tablecolumns x\n")
            h.write("tableenergies x\n")
            h.write("tableenergies asc\n")
            h.write("tableenergies desc\n")
            if shots:
                os.makedirs(shots, exist_ok=True)
                h.write("snap %s/organizer.png\n" % shots)
            h.write("reparseoutputs %s\n" % u)

        def after_reparse(_display):
            deadline = time.monotonic() + 90
            while time.monotonic() < deadline:
                try:
                    if abs(float(ET.parse(energy_file).getroot().text) - stored_energy) < 1e-8:
                        break
                except (OSError, ET.ParseError, TypeError, ValueError):
                    pass
                time.sleep(1)
            with open(cmds, "a") as h:
                h.write("table file://%s\n" % project)
                h.write("tableenergies reparsed\n")
                h.write("tablecontextmenu %s\n" % u)
                h.write("tablecontextmenu %s file://%s/deep\n" % (u, project))
                # The two rows are still selected: a tree click is the project.
                h.write("treecontextmenu file://%s\n" % project)
                h.write("panelkind %s\n" % u)
                h.write("panelrows x\n")
                h.write("newprompt file://%s project\n" % project)
                h.write("dialoginfo\n")
            time.sleep(13)

        result = apps.run(display, "organizer", windowTimeout=60, settle=40,
                          env={"ECCE_TEST_ORGANIZER": cmds,
                               "ECCE_ORGANIZER_OPEN": "file://" + project,
                               "ECCE_LOCAL_DATA": data}, inspect=after_reparse)
        log = result.log or ""
        if result.crashed:
            check(False, "the Organizer ran", "CRASHED (%s)" % result.signalName)
            return

        def ans(word):
            return re.findall(r"ECCE_TEST_ORGANIZER: %s .*?: (.*)$" % word, log, re.M)
        menus = ans("menulabels")
        if not check(len(menus) == 2, "the hooks answered", log[-1500:]):
            return
        m = [x.strip() for x in menus[0].split(" | ")]
        tree = ans("treecontextmenu")
        if not check(len(tree) == 2, "the tree menu hooks answered", log[-1500:]):
            return
        calc_tree = tree[0].replace("&", "")
        # Pick the table answers by how many rows were asked about: the
        # log does not keep the order the commands were written in.
        rows = re.findall(r"ECCE_TEST_ORGANIZER: tablecontextmenu (.*?): (ok.*)$", log, re.M)
        one = [a for q, a in rows if len(q.split()) == 1]
        two = [a for q, a in rows if len(q.split()) == 2]
        calc_table = "|".join(one[:1]).replace("&", "")
        check(menu_shape.paths(calc_tree) == menu_shape.CALC,
              "calculation menu has exactly the agreed paths, in order",
              menu_shape.paths(calc_tree))
        want_top = [x for x in menu_shape.CALC if ">" not in x]
        check(menu_shape.top(calc_tree) == want_top,
              "calculation menu has the %d agreed top-level entries" % len(want_top),
              menu_shape.top(calc_tree))
        check("|" + calc_tree == "|" + calc_table,
              "tree and table build the same menu for a calculation",
              (calc_tree, calc_table))
        for problem in menu_shape.shape_problems(calc_tree):
            check(False, "calculation menu shape", problem)
        for problem in menu_shape.shape_problems(calc_table):
            check(False, "table menu shape", problem)
        # The menulabels hook lists the same entries, "/" inside a submenu.
        check([x.replace("/", ">").replace(" (disabled)", "") for x in m[1:]] ==
              menu_shape.CALC, "menulabels lists the same paths", m)
        for bad in ("Builder", "Calculation Editor", "Basis Set Tool", "Viewer",
                    "Checks", "Rank", "Exclude", "Include again", "New Series",
                    "Supporting", "New from This", "Continue", "New..."):
            check(not any(bad in x for x in m), "calculation menu has no " + bad, m)
        for gone, was in (("Cut", "Move or Copy>Cut"), ("Paste", "Move or Copy>Paste")):
            check(gone not in menu_shape.top(calc_tree),
                  gone + " is inside Move or Copy, not at the top", was)
        several = "|".join(two[:1]).replace("&", "")
        check(menu_shape.paths(several) == menu_shape.SEVERAL,
              "two calculations: exactly the agreed paths, in order",
              menu_shape.paths(several))
        for problem in menu_shape.shape_problems(several):
            check(False, "several-calculation menu shape", problem)
        check(menu_shape.top(tree[1].replace("&", "")) == menu_shape.FOLDER_TOP,
              "a project's tree menu has exactly the agreed top-level entries, "
              "with two rows still selected in the table",
              menu_shape.top(tree[1]))
        rows = "".join(ans("panelrows"))
        m = re.search(r"viewer-end=(\d+) progress=(\d+) height=(\d+)", rows)
        check(m is not None and int(m.group(1)) <= int(m.group(2)),
              "a finished calculation's Viewer button is above its progress", rows)
        check("(x) Inside menus|( ) In the top folder" in log,
              "New Project says where the project goes and offers the top folder",
              re.findall("ECCE_TEST_ORGANIZER: dialoginfo.*", log))
        f = menus[1]
        check("Compare Energies..." in f, "a folder offers Compare Energies", f)
        check("Checks" not in f and "Rank" not in f, "a folder has no Checks or Rank", f)

        heads = [x.strip() for x in " ".join(ans("tablecolumns")).split("|")]
        check("Total energy" in heads and "Type" in heads, "table has Type and Total energy", heads)
        check(not any(x in heads for x in ("Viewed", "Size", "Application")),
              "table has no Viewed, Size or Application column", heads)
        en = ans("tableenergies")
        def cells(answer):
            return dict(x.strip().split("=", 1) for x in answer.split("|")[1:])

        value = cells(en[0]).get("water", "") if en else ""
        check(re.fullmatch(r"−\d+\.\d{6}", value) is not None,
              "negative Total energy requires U+2212 and six decimals", value)
        check(bool(value) and abs(float(value.replace("−", "-")) - initial_energy) < 5e-7,
              "Total energy equals the stored negative energy", value)
        for direction, expected in ((1, ["deep", "water", "small", "positive"]),
                                    (2, ["positive", "small", "water", "deep"])):
            names = list(cells(en[direction])) if len(en) > direction else []
            check(names[:4] == expected and set(names[4:]) == {"empty_a", "empty_b"},
                  "Total energy sorts numerically with empty cells last (%s)" %
                  ("ascending" if direction == 1 else "descending"), names)
        latest = cells(en[-1]).get("water", "") if len(en) >= 4 else ""
        check(bool(latest) and abs(float(latest.replace("−", "-")) - stored_energy) < 5e-7,
              "after Re-Parse Outputs the table shows the new stored energy", latest)
        check("REPARSE: Re-parse finished: 1 done" in log,
              "Re-Parse Outputs completed", log[-1500:])
    finally:
        shutil.rmtree(data, ignore_errors=True)
        shutil.rmtree(work, ignore_errors=True)


def main():
    def checkApp(display, name, results, verbose=False):
        run(display)
        if failures:
            results.fail("menus", "menus wrong: %s" % ", ".join(failures))
    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "organizer"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
