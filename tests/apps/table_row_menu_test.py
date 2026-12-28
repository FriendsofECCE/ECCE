#!/usr/bin/env python3
"""The right-click menu of a row of the Organizer's table, headless.

The folder is selected in the tree; every item must act on the row's
calculation.  Duplicate with Final Geometry is tried on finished bands as well:
one whose highest point is an end, or whose images are not stored, is not
copied; a good one goes on from its highest interior image.
Exit 77 (skip) without an install or Xvfb.
"""
import os
import re
import shutil
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps       # noqa: E402
import menu_shape # noqa: E402
import run_tests  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(HERE))
META = os.path.join(ROOT, "tools", "screenshots", "data", "project.ecce-meta")
EXAMPLES = os.path.join(ROOT, "data", "client", "examples")
SN2 = os.path.join(EXAMPLES, "workflows", "sn2-cl-ch3br")
IRC = os.path.join(SN2, "g16-irc", "stored", "sn2_irc")
QST = os.path.join(SN2, "g16-qst3", "stored", "sn2_qst3")
GOOD = os.path.join(EXAMPLES, "organic", "reactions", "orca-sn2_irc", "stored", "sn2_irc")
WATER = os.path.join(HERE, "fixtures", "calc-water-opt")
LAST = "Duplicate with Final Geometry"
failures = []


def check(ok, what, detail=""):
    print("%s %s%s" % ("ok   " if ok else "FAIL ", what,
                       "\n      " + str(detail)[-600:] if detail and not ok else ""), flush=True)
    if not ok:
        failures.append(what)


def read(*path):
    try:
        with open(os.path.join(*path), errors="replace") as h:
            return h.read()
    except OSError:
        return ""


def runtype(calc):
    m = re.search(r"ecce:runtype\t\t(.*)", read(calc, ".ecce-meta"))
    return m.group(1) if m else ""


def structure(calc):
    text = read(calc, "Parameters", "chemsys.mvm")
    return [[float(x) for x in m] for m in re.findall(
        r"^[A-Z][a-z]? (-?\d+\.\d+) (-?\d+\.\d+) (-?\d+\.\d+)", text, re.M)]


def run(display):
    data = tempfile.mkdtemp(prefix="ecce-rowmenu-data-")
    work = tempfile.mkdtemp(prefix="ecce-rowmenu-")
    try:
        project = os.path.join(data, "users", "local", "rows")
        os.makedirs(project)
        shutil.copy(META, os.path.join(project, ".ecce-meta"))

        def add(name, source, kind=""):
            calc = os.path.join(project, name)
            shutil.copytree(source, calc, symlinks=True)
            if kind:
                meta = os.path.join(calc, ".ecce-meta")
                text = re.sub(r"(ecce:runtype\t\t).*", r"\g<1>" + kind, read(meta))
                with open(meta, "w") as h:
                    h.write(text)
                with open(os.path.join(calc, "Parameters", "SetupParams"), "a") as h:
                    h.write("ES.Runtype.GeomOpt.QSTReactant|../a||1|1|text_input\n"
                            "ES.Runtype.GeomOpt.QSTProduct|../b||1|1|text_input\n")
        add("endhigh", IRC, "Transition State (NEB)")
        add("noimages", QST, "Transition State (NEB-CI)")
        add("good", GOOD, "Transition State (NEB-CI)")
        add("qst", QST)
        for name in ("water", "gone", "cut", "again", "wf"):
            add(name, WATER)
        # A site-screen folder inside the project: its host is there, not in
        # the project, so its row must offer the results of itself.
        sites = os.path.join(project, "sites")
        os.makedirs(sites)
        shutil.copy(META, os.path.join(sites, ".ecce-meta"))
        shutil.copytree(WATER, os.path.join(sites, "host"), symlinks=True)
        items = [("endhigh", LAST), ("noimages", LAST), ("good", LAST), ("qst", LAST),
                 ("water", "Duplicate"), ("water", LAST),
                 ("water", "Follow-up Calculations>" + menu_shape.FUKUI),
                 ("water", "Rename"), ("water", "Move or Copy>Copy"),
                 ("water", "Move or Copy>Paste"),
                 ("cut", "Move or Copy>Cut"), ("gone", "Delete"),
                 ("wf", "Workflow>Make Workflow..."),
                 ("again", "Run Control>Re-Parse Outputs"),
                 ("again", "Run Control>Reset for Rerun"),
                 ("water", "Run Control>Launch...")]
        cmds = os.path.join(work, "commands")
        with open(cmds, "w", encoding="utf-8") as h:
            h.write("tablecontextmenu file://%s/water\n" % project)
            h.write("tablecontextmenu file://%s/sites\n" % project)
            for name, item in items:
                h.write("tablecontextclick file://%s/%s %s\n" % (project, name, item))
        result = apps.run(display, "organizer", windowTimeout=60, settle=200,
                          env={"ECCE_TEST_ORGANIZER": cmds,
                               "ECCE_ORGANIZER_OPEN": "file://" + project,
                               "ECCE_LOCAL_DATA": data})
        log = result.log or ""
        check(not result.crashed, "the Organizer ran", result.signalName)
        menu = re.search(r"tablecontextmenu \S+/water: (ok.*)", log)
        # The project holds a workflow, so Workflow also lists "Move into" it.
        got = [x for x in menu_shape.paths(menu.group(1))
               if not x.startswith("Workflow>Move into ")] if menu else None
        check(menu is not None and got == menu_shape.CALC,
              "a table row has exactly the agreed calculation menu",
              menu.group(1) if menu else log[-600:])
        folder = re.search(r"tablecontextmenu \S+/sites: (ok.*)", log)
        check(folder is not None and
              "Site Screening Results" in menu_shape.paths(folder.group(1)),
              "a nested site-screen folder's row offers its Site Screening Results",
              folder.group(1) if folder else log[-600:])
        if os.environ.get("ECCE_ROWMENU_LOG"):
            shutil.copy(cmds, os.environ["ECCE_ROWMENU_LOG"] + ".cmds")
            with open(os.environ["ECCE_ROWMENU_LOG"], "w") as h:
                h.write(log + "\n" + "\n".join(sorted(os.listdir(project))))
        for name, item in items:
            m = re.search(r"tablecontextclick \S+/%s %s: (.*)" % (name, re.escape(item)), log)
            check(m is not None and m.group(1).startswith("ok"), "%s: %s chosen" % (name, item),
                  m.group(1) if m else log)
        there = set(os.listdir(project))

        def copies(name):
            return sorted(x for x in there if x != name and re.match(name + r"\W|" + name + "_", x))
        for name, why in (("endhigh", "highest point of the band is its end"),
                          ("noimages", "images of the band are not stored")):
            check(not copies(name), name + ": nothing copied", copies(name))
            check(re.search(r"/%s [^\n]*Nothing was copied: .*%s" % (name, why), log) is not None, name + ": the reason is given")
        check(len(copies("good")) == 1, "good band: one copy", sorted(there))
        if copies("good"):
            new = os.path.join(project, copies("good")[0])
            check(runtype(new) in ("IRC", "Vibration") or "Vibration" in runtype(new),
                  "good band: the copy's run type", runtype(new))
            check(not re.search(r"QST(Reactant|Product)\|[^|]", read(new, "Parameters", "SetupParams")),
                  "good band: no reactant and product")
            frame = re.search(r'<step number="13">(.*?)</step>', read(GOOD, "Props", "IRCGEOM"), re.S)
            flat = [float(x) for x in frame.group(1).split()]
            want = [flat[k:k + 3] for k in range(0, 18, 3)]
            got = structure(new)
            check(len(got) == 6 and max(abs(a - b) for p, q in zip(got, want)
                                        for a, b in zip(p, q)) < 1e-5,
                  "good band: the structure is its highest image", (got, want))
        check(len(copies("qst")) == 1, "a finished QST search is copied", sorted(there))
        check(len(copies("water")) >= 3, "Duplicate, Continue and Paste made copies of the row", sorted(there))
        check(len(copies("water")) >= 5, "Fukui made two calculations of the row", copies("water"))
        check("gone" not in there, "Delete removed the row's calculation")
        check(os.path.isdir(project) and "cut" in there, "Cut alone removes nothing")
        check(not os.path.isdir(os.path.join(project, "again", "Props", "TEVEC")) and
              "REPARSE: Re-parse finished: 1 done" in log, "Re-Parse read the row", log)
        check(len(os.listdir(os.path.dirname(project))) == 1, "the folder itself was not copied",
              os.listdir(os.path.dirname(project)))
    finally:
        shutil.rmtree(data, ignore_errors=True)
        shutil.rmtree(work, ignore_errors=True)


def main():
    def checkApp(display, name, results, verbose=False):
        run(display)
        if failures:
            results.fail("row menu", ", ".join(failures))
    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "organizer"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
