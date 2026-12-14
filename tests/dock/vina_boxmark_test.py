#!/usr/bin/env python3
"""#1386: ES.Runtype.Vina.BoxUnplaced makes ai.vina warn; clearing it silences it.
Also checks that the set-up route sets the key and the box route clears it."""
import os
import subprocess
import sys
import tempfile

REPO = sys.argv[1] if len(sys.argv) > 1 else os.getcwd()
BUILD = sys.argv[2] if len(sys.argv) > 2 else ""
SPLIT = ""
for d in ("bin", "src/dock", "."):
    c = os.path.join(BUILD, d, "ecce-docksplit")
    if BUILD and os.path.exists(c):
        SPLIT = c
        break
fails = []


def check(ok, what):
    print(("ok   " if ok else "FAIL ") + what)
    if not ok:
        fails.append(what)


def ai(extra):
    tmp = tempfile.mkdtemp(prefix="boxmark-")
    open(os.path.join(tmp, "x.param"), "w").write(
        "title:\tt\nTheory:\tVina\nCategory:\tSE\nRunType:\tDocking (Vina)\n"
        "Charge:\t0\nES.ChemSys.Multiplicity:\t1\n"
        "ES.Runtype.Docking.LigandAtoms:\t4-6\n" + extra)
    atoms = [("C", 0, 0, 0), ("C", 1.5, 0, 0), ("O", 2.2, 1.1, 0),
             ("C", 0, 0, 6), ("C", 1.5, 0, 6), ("O", 2.2, 1.1, 6)]
    frag = ["x", "title:\tt", "type:\tmolecule", "num_atoms:\t6",
            "atom_info:\tsymbol cart", "atom_list:"]
    frag += [" %s %s %s %s" % a for a in atoms]
    open(os.path.join(tmp, "x.frag"), "w").write("\n".join(frag) + "\n")
    open(os.path.join(tmp, "vina.vinain"), "w").write("##chemsys##\n")
    r = subprocess.run([sys.executable, os.path.join(REPO, "scripts/parsers/ai.vina"),
                        "-p", "-f", "-n", "x", "-t", "vina.vinain"], cwd=tmp,
                       env=dict(os.environ, ECCE_HOME=REPO, ECCE_DOCKSPLIT=SPLIT),
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    return r.stdout


def src(p):
    return open(os.path.join(REPO, p)).read()


if not SPLIT:
    print("skip: no ecce-docksplit under the build directory")
    sys.exit(77)
W = "search box has not been placed"
check(W in ai("ES.Runtype.Vina.BoxUnplaced:\t1\n"), "flag set: ai.vina warns")
check(W not in ai("ES.Runtype.Vina.BoxUnplaced:\t0\n"), "flag cleared: no warning")
check(W not in ai(""), "no flag: no warning")
check(W not in ai("ES.Runtype.Vina.BoxUnplaced:\t1\nES.Runtype.Vina.BoxAuto:\t0\n"),
      "hand box: no warning")
# #1420: the merged structure shows the ligand parked beside the receptor, and
# the user's first reading is that the split went wrong.  Wherever the unplaced
# box is announced, it has to say that the ligand was set aside on purpose,
# that its position means nothing now, and that Vina will find it in the box.
said = ai("ES.Runtype.Vina.BoxUnplaced:\t1\n")
for phrase in ("on purpose", "means nothing", "searches for its position"):
    check(phrase in said, "ai.vina explains the parked ligand (#1420): %r" % phrase)
notes = src("src/apps/calced/CalcEd.C")
for phrase in ("on purpose", "means nothing", "searches for ",
               "its position inside the box"):
    check(phrase in notes, "the Notes panel explains it too (#1420): %r" % phrase)
setup = src("src/dsm/edsiimpl/DockSetupCalc.C")
check('"ES.Runtype.Vina.BoxUnplaced"' in setup and 'np.setValue("1")' in setup,
      "set-up route stores the flag as 1")
check('"ES.Runtype.Vina.BoxUnplaced", "0"' in src("src/apps/builder/BuilderVinaBox.C"),
      "Docking Box Around Selection clears it")
sys.exit(1 if fails else 0)
