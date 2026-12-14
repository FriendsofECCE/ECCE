#!/usr/bin/env python3
"""
Tools > Add Hydrogens finishes a crystal structure (#1443).

A hand round found Add Hydrogens leaving six open bonds (Nub6) on a PDB
downloaded from the RCSB, which the Calculation Editor then refuses to
launch ("the molecule has open bonds") with nothing saying where they are.

The Builder imports the receptor, runs the menu's own Add Hydrogens through
the `addhydrogens` script hook, and reports how many hydrogens it made and
how many open bonds it left, with the residues they are in.

Exit 77 (skip) without an install, Xvfb or the fixture.
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)

import builder_import_pdb_test as bip   # noqa: E402
import addh_styles                      # noqa: E402

PDB = os.path.join(REPO, "tests", "dock", "fixtures", "1iep.pdb")

IMG = os.environ.get("ECCE_ADDH_IMAGES", "/tmp/addh-1443")


def png(name):
    return "saveimage %s 1 white" % os.path.join(IMG, name + ".png")


SCRIPT = ["wait 2000", "import " + PDB, "wait 4000", png("a-before"), "wait 3000",
          "addhydrogens", "wait 8000", png("b-after"), "wait 3000",
          "showh off", "wait 3000", png("b-hidden"), "wait 3000",
          "showh on", "wait 3000", png("b-shown-again"), "wait 3000",
          "quit"]


def problemsIn(log):
    problems = []
    for line in log.splitlines():
        if "ECCE_BUILDER_SCRIPT" in line and "FAIL" in line:
            problems.append(line.strip())
    with open(os.path.join(IMG, "builder.log"), "w") as out:
        out.write(log)
    #  What the viewer draws, measured on its own images: the hydrogens
    #  change the picture, and Show Hydrogen Atoms off gives it back.
    def img(n):
        with open(os.path.join(IMG, n + ".png"), "rb") as f:
            return f.read()
    try:
        if img("b-after") == img("a-before"):
            problems.append("the picture is the same before and after Add Hydrogens")
        if img("b-hidden") != img("a-before"):
            problems.append("Show Hydrogen Atoms off does not restore the heavy-atom picture")
        if img("b-shown-again") != img("b-after"):
            problems.append("Show Hydrogen Atoms on does not restore the hydrogens")
    except OSError as e:
        problems.append("no image: %s" % e)
    m = re.search(r"addhydrogens h=(\d+) added=(\d+) nubs=(\d+) in(.*)", log)
    if not m:
        problems.append("no addhydrogens line; last of the log: %s"
                        % " | ".join(log.splitlines()[-8:]))
        return problems
    h, added, nubs, where = (int(m.group(1)), int(m.group(2)),
                             int(m.group(3)), m.group(4).strip())
    #  1iep is a 2 266-atom heavy-atom crystal structure: a protein that size
    #  takes a few thousand hydrogens, so a handful means it did almost
    #  nothing.
    if added < 3000:
        problems.append("Add Hydrogens added %d of %d hydrogens" % (added, h))
    if nubs:
        problems.append("Add Hydrogens left %d open bond(s), in %s" % (nubs, where))
    b = re.search(r"addhydrogens hbonds bad=(\d+) of (\d+)(.*)", log)
    if not b:
        problems.append("no hbonds line after addhydrogens")
    elif int(b.group(1)):
        problems.append("%s of %s hydrogens lack exactly one bond to a heavy "
                        "atom within 1.4 A: %s" % (b.group(1), b.group(2),
                                                   b.group(3).strip()))
    d = re.search(r"addhydrogens drawn bonds=(\d+) hydrogens_without=(\d+)", log)
    if not d:
        problems.append("no drawn-bonds line after addhydrogens")
    elif int(d.group(2)):
        problems.append("%s hydrogens are missing from the drawn bond list "
                        "(%s bonds): they draw as crosses" % (d.group(2), d.group(1)))
    print("%s  1iep Add Hydrogens: h=%d added=%d nubs=%d %s"
          % ("FAIL" if problems else "PASS", h, added, nubs, where))
    return problems


def main():
    #  A missing fixture is a skip, never a pass: the harness counts an app
    #  that recorded no check as a pass otherwise (#1309).
    if not os.path.exists(PDB):
        print("SKIP: the fixture %s is not here" % PDB)
        return 77
    os.makedirs(IMG, exist_ok=True)
    #  One Builder run, on the import test's launcher: its three cases are
    #  its own and are not paid for here.
    opening = ["wait 2000", "import " + PDB, "wait 4000"]
    styled = addh_styles.cases(opening, IMG, "plain", addh_styles.STYLES[:3])

    def finalCheck(log):
        problems, lines = addh_styles.judge(IMG, "plain", addh_styles.STYLES[:3])
        for l in lines:
            print("  " + l)
        return problems

    def logOnly(name):
        def check(log):
            with open(os.path.join(IMG, name + ".log"), "w") as out:
                out.write(log)
            return [l.strip() for l in log.splitlines()
                    if "ECCE_BUILDER_SCRIPT" in l and "FAIL" in l]
        return check

    bip.CASES = [(SCRIPT, "builder-addh", problemsIn)]
    for i, (script, name) in enumerate(styled):
        last = i == len(styled) - 1
        chk = logOnly(name)
        if last:
            def chk(log, base=chk):
                return base(log) + finalCheck(log)
        bip.CASES.append((script, name, chk))
    return bip.main()


if __name__ == "__main__":
    sys.exit(main())
