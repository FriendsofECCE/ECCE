#!/usr/bin/env python3
"""Builder: measured labels, rotation handles, a constraint and the selection
through delete, Undo and Redo (#1513).

    tests/apps/builder_undo_labels_test.py [--build DIR] [--keep]
Undo replaces the structure by a copy, so whatever is attached to atoms has to
find them again.  Headless on benzene.car through ECCE_BUILDER_SCRIPT.  The
allocator overwrites freed memory (MALLOC_PERTURB_), so a pointer into the old
structure ends the program instead of passing by luck.

Exit status 77 (skip) without Xvfb or the built Builder.
"""
import argparse
import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tests", "launch"))

import builder_edit_bugs_test as eb  # noqa: E402
import builder_overlay_test as bo  # noqa: E402
import harness  # noqa: E402
from harness import say  # noqa: E402

check = eb.check
FREED = {"MALLOC_PERTURB_": "165",
         "GLIBC_TUNABLES": "glibc.malloc.tcache_count=0"}
DELETE = ["menu Edit|Delete Selection", "wait 300"]
SHOW = ["wait 300", "measurelabels"]


def shown(text):
    """The measures at each "measurelabels": a list of {atoms: value}."""
    out = []
    for line in text.splitlines():
        if re.match(r"BUILDER: \d+ atoms$", line):
            out.append({})
        m = re.match(r"BUILDER: measure (\d[\d-]*) = (\S+)", line)
        if m and out:
            out[-1][m.group(1)] = float(m.group(2))
    return out


def near(got, want):
    return set(got) == set(want) and all(
        abs(abs(got[k]) - want[k]) < 0.02 for k in want)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", default=os.path.join(REPO, "build-cmake"))
    ap.add_argument("--keep", action="store_true")
    args = ap.parse_args()
    build = os.path.abspath(args.build)
    if not shutil.which("Xvfb"):
        harness.skip("Xvfb is not installed")
    harness.prerequisites(build, ())
    if not os.access(os.path.join(build, "builder"), os.X_OK):
        harness.skip("builder is not built in %s" % build)
    import xdisplay

    s = harness.Session(build, "undolabels", {}, local=True, keep=args.keep)
    for exe in bo.GUI:
        harness.link(os.path.join(build, exe), os.path.join(s.home, "bin", exe))
    wrappers = os.path.join(s.state, "wrappers")
    shutil.rmtree(wrappers, ignore_errors=True)
    shutil.copytree(os.path.join(build, "wrappers"), wrappers)
    for entry in os.listdir(wrappers):
        os.chmod(os.path.join(wrappers, entry), 0o755)
    display = None
    try:
        if not s.services(True):
            check(False, "services came up")
            return 1
        display = xdisplay.Display().__enter__()
        env = s.env({"DISPLAY": display.name, "GTK_THEME": "Adwaita",
                     "PATH": wrappers + os.pathsep + s.env()["PATH"]})

        def builder(name, lines):
            text = eb.runBuilder(s, env, wrappers, name,
                                 ["wait 3000"] + lines + ["quit"], extra=FREED)
            alive = "ECCE_BUILDER_SCRIPT: quit" in text
            if not check(alive and "FAIL" not in text,
                         "%s: the Builder runs to the end" % name):
                say("\n".join("      | " + l for l in text.splitlines()[-15:]))
            return text, shown(text)

        #  Carbons are 1-6, hydrogens 7-12.
        #  The ring of benzene.car is not quite flat: this torsion is 0.075°.
        ring = {"3-4": 1.395, "3-4-5": 120.0, "2-3-4-5": 0.075}
        text, got = builder("steps", [
            "measure dist 3 4", "measure angle 3 4 5", "measure torsion 2 3 4 5",
            "select 1 2", "manipulator sphere", "manipulator wheel",
            "constraints select 3 4", "constraints press constrain yes",
            "select 12"] + DELETE + ["select 11"] + DELETE + SHOW +
            ["undo"] + SHOW + ["undo"] + SHOW + ["constraints list"] +
            ["redo", "redo"] + SHOW + ["selection", "undo", "undo", "selection"] +
            ["select 12"] + DELETE + ["add C Tetrahedral 6 0 0",
             "measure dist 1 2"] + SHOW + ["undo", "undo", "undo"] + SHOW)
        check(len(got) == 6 and all(near(g, ring) for g in got[:4] + got[5:]),
              "steps: every label stays on its atoms through Undo and Redo (%s)"
              % got)
        check(len(got) == 6 and "1-2" in got[4],
              "steps: a distance measured after the Undos is there")
        rows = re.findall(r"BUILDER: constraints rows=(\d+)", text)
        check(rows[-1:] == ["1"], "steps: the constraint is kept (%s)" % rows)
        sel = re.findall(r"BUILDER: selection atoms=(\d+) bonds=\d+ drawn=(\d+)",
                         text)
        check(len(sel) == 2 and all(a == d for a, d in sel),
              "steps: the selection drawn is the one in use (%s)" % sel)

        text, got = builder("numbers", [
            "measure dist 3 4", "select 1"] + DELETE + SHOW + ["undo"] + SHOW +
            ["redo"] + SHOW)
        check(len(got) == 3 and near(got[0], {"2-3": 1.395}) and
              near(got[1], {"3-4": 1.395}) and near(got[2], {"2-3": 1.395}),
              "numbers: a label follows its atoms when an earlier atom goes (%s)"
              % got)

        text, got = builder("lost", [
            "measure dist 3 9", "measure dist 3 4", "select 9"] + DELETE + SHOW +
            ["undo"] + SHOW + ["redo", "undo", "undo", "undo"] + SHOW)
        check(len(got) == 3 and near(got[0], {"3-4": 1.395}) and
              "3-4" in got[1] and got[2] == {},
              "lost: the label of a deleted atom goes, the other stays (%s)" % got)

        text, got = builder("clean", [
            "measure dist 3 4", "clean", "wait 2000"] + SHOW + ["undo"] + SHOW +
            ["redo"] + SHOW + ["undo"] + SHOW)
        check(len(got) == 4 and all(set(g) == {"3-4"} for g in got) and
              near(got[1], {"3-4": 1.395}) and near(got[3], {"3-4": 1.395}) and
              got[0] == got[2],
              "clean: the label shows the distance of each step (%s)" % got)

        #  The selection at the time of the Redo is another one.
        text, got = builder("remeasure", [
            "measure dist 3 4", "measure angle 3 4 5", "select 12"] + DELETE +
            ["undo", "undo", "undo", "redo", "redo"] + SHOW)
        check(len(got) == 1 and near(got[0], {"3-4": 1.395, "3-4-5": 120.0}),
              "remeasure: Redo measures the same atoms (%s)" % got)
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()
    say("FAILED: " + "; ".join(eb.failures) if eb.failures else "PASSED")
    return 1 if eb.failures else 0


if __name__ == "__main__":
    sys.exit(main())
