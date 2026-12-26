#!/usr/bin/env python3
"""
No input file for a fragment (#1542).  Symmetry > Find Irreduc. Frag. in the
Builder leaves the symmetry-unique atoms (O and one H of water) with the point group
beside them.  The inputs are written from the stored atoms, so such a
structure is not ready, and Save writes no input; the whole molecule with the
same point group is ready and all its atoms are written.

The Builder marks the part in the structure's file (drawn_atoms).  A file from
before the mark has none: the atoms of benzene lack D6h, so they are known as a
part; O and H alone have C2v as well, so they are written and a sentence says so.

Same installed tree, isolation and services as run_tests.py.  Exit 77 (skip)
without an install or Xvfb.
"""

import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)

import fixture    # noqa: E402
import run_tests  # noqa: E402
import symmetry_find_test as sym  # noqa: E402
import calced_constraints_line_test as cl  # noqa: E402

FIX = os.path.join(HERE, "fixtures")
ORCA = os.path.join(FIX, "calc-orca-water-ccpvdz")
WHOLE = [("O", 0.0, 0.0, 0.0), ("H", 0.922641, 0.0, 0.652406),
         ("H", -0.922641, 0.0, 0.652406)]
WATER = [WHOLE[0], WHOLE[2]]
# On a mirror plane of D6h as genmol sets it, 15 degrees from x.
BENZENE = [("C", 1.347467, 0.361053, 0.0), ("H", 2.397428, 0.642389, 0.0)]
NUMBER = {"H": 1, "C": 6, "O": 8}
PART, ALL, OLD = "symmetry_unique", "whole", ""
# label, stored calculation, code to switch to, atoms, point group, mark, ready
CASES = [
    ("orca", ORCA, "", WATER, "C2v", PART, False),
    ("g16", os.path.join(FIX, "calc-polar-h2o-g16"), "", WATER, "C2v", PART, False),
    ("nwchem", os.path.join(FIX, "calc-water-opt"), "", WATER, "C2v", PART, False),
    ("ecceqm", os.path.join(REPO, "tests", "ecceqm", "fixtures", "h2o-geometry"),
     "", WATER, "C2v", PART, False),
    ("benzene", ORCA, "MOPAC", BENZENE, "D6h", PART, False),
    ("benzene-old", ORCA, "MOPAC", BENZENE, "D6h", OLD, False),
    ("water-old", ORCA, "", WATER, "C2v", OLD, True),
    ("whole", ORCA, "", WHOLE, "C2v", ALL, True),
    ("whole-old", ORCA, "", WHOLE, "C2v", OLD, True),
]


def mvm(atoms, group, mark):
    rows = ["title: s", "type: molecule"]
    if mark:
        rows += ["fragment_attributes:", "  point_group: " + group,
                 "  drawn_atoms: " + mark, "end_fragment_attributes:"]
    rows += ["num_atoms: %d" % len(atoms),
             "atom_info: symbol cart", "atom_list: "]
    rows += ["%s %.6f %.6f %.6f" % a for a in atoms]
    rows += ["attr_list:"] + [" 0.000000   1   0   0   0"] * len(atoms)
    rows += ["atom_type_list:"] + ["%9d   2" % NUMBER[a[0]] for a in atoms]
    return "\n".join(rows + ["num_bonds: 0", "bond_list: ", ""])


def store(calc, atoms, group, mark):
    open(os.path.join(calc, "Parameters", "chemsys.mvm"), "w").write(
        mvm(atoms, group, mark))
    meta = os.path.join(calc, ".ecce-meta")
    text = open(meta, errors="surrogateescape").read()
    # Not run, so that Save is allowed to change it.
    text = re.sub(r"(ecce:state\t\t)[^\n]*", r"\g<1>Ready", text)
    open(meta, "w", errors="surrogateescape").write(text)
    # The point group is stored with the structure's file.
    meta = os.path.join(calc, "Parameters", ".ecce-meta")
    text = open(meta).read() if os.path.exists(meta) else ""
    text = "".join(l for l in text.splitlines(True)
                   if not re.match(r"chemsys\.mvm\t.*(symmetrygroup|useSymmetry)\t", l))
    for key, value in (("symmetrygroup", group), ("useSymmetry", "true")):
        text += "chemsys.mvm\thttp://www.emsl.pnl.gov/ecce:%s\t\t%s\n" % (key, value)
    open(meta, "w").write(text)


def inputs(calc):
    """Name and text of what a code would read."""
    folder = os.path.join(calc, "Inputs")
    return {n: open(os.path.join(folder, n), errors="replace").read()
            for n in sorted(os.listdir(folder))
            if os.path.isfile(os.path.join(folder, n))}


def atomLines(files):
    """The most atom lines (element, three coordinates) in any one file."""
    atom = re.compile(r'^\s*"?[A-Z][a-z]?\d*"?[\s,]+(-?\d+\.\d+\S*[\s,]+){2}', re.M)
    return max([len(atom.findall(t)) for t in files.values()] or [0])


def main():
    def checkApp(display, name, results, verbose=False):
        folder = os.path.join(fixture.stateDir(), "irreducible-localdata")
        shutil.rmtree(folder, ignore_errors=True)
        project = os.path.join(folder, "users", "local", "p")
        os.makedirs(project)
        shutil.copy(cl.PROJECT_META, os.path.join(project, ".ecce-meta"))
        os.environ["ECCE_LOCAL_DATA"] = folder
        os.environ["ECCE_TEST_DIALOG_CLOSE"] = "2"
        os.environ["ECCE_TEST_DIALOG_ANSWER"] = "yes"
        restorePrefs = fixture.settleUpgradeNotices()
        try:
            for label, source, code, atoms, group, mark, ready in CASES:
                calc = os.path.join(project, label)
                shutil.copytree(source, calc, symlinks=True)
                shutil.rmtree(os.path.join(calc, "Inputs"), ignore_errors=True)
                os.makedirs(os.path.join(calc, "Inputs"))
                store(calc, atoms, group, mark)
                steps = ["wait 6000"]
                if code:
                    steps += ["code " + code, "wait 4000"]
                steps += ["info", "button save", "wait 6000", "quit"]
                log = sym.scripted(display, "calced", "ECCE_CALCED_SCRIPT", steps,
                                   "file://" + calc + "/")
                m = re.search(r"CALCED: notready=(.*) outline=", log)
                said = m.group(1) if m else "?"
                files = inputs(calc)
                if os.environ.get("IRREDUCIBLE_SHOW"):
                    print("== %s: notready=%r" % (label, said))
                    print("\n".join(re.findall(r"CALCED: formula=[^\n]*", log)))
                    for n, t in files.items():
                        print("-- %s\n%s" % (n, "\n".join(l for l in t.splitlines() if not re.match(r"\s*(\d|[SPD] +\d)", l))[:1300]))
                if ready:
                    sym.check(said == "" and atomLines(files) == len(atoms),
                              "%s: ready, and all %d atoms are written (%r, %d)"
                              % (label, len(atoms), said, atomLines(files)),
                              run_tests._tail(log, 20))
                    doubt = "atoms drawn are used as the whole molecule" in log
                    sym.check(doubt == (atoms is WATER),
                              "%s: the doubt about the atoms is %s"
                              % (label, "said" if atoms is WATER else "not raised"),
                              run_tests._tail(log, 20))
                else:
                    sym.check("Gen. Molecule" in said,
                              "%s: the editor names the way to the whole "
                              "molecule (%r)" % (label, said),
                              run_tests._tail(log, 20))
                    sym.check(atomLines(files) == 0,
                              "%s: no input of a fragment (%d atoms in %s)"
                              % (label, atomLines(files), sorted(files)))
        finally:
            restorePrefs()
            for var in ("ECCE_LOCAL_DATA", "ECCE_TEST_DIALOG_CLOSE",
                        "ECCE_TEST_DIALOG_ANSWER"):
                os.environ.pop(var, None)
        if sym.failures:
            results.fail("irreducible-deck", "%d wrong: %s"
                         % (len(sym.failures), "; ".join(sym.failures)))
    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "calced"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
