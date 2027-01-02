#!/usr/bin/env python3
"""
Saving a stored calculation in the Calculation Editor regenerates its deck;
the decks must not change when the generator code is refactored (DeckWriter,
#621).  One calculation per code (ORCA, Gaussian-16, NWChem and ECCE-QM from
stored fixtures; MOPAC, xTB, Quantum ESPRESSO and CP2K by switching the ORCA
water calculation to that code; Quantum ESPRESSO also as an earlier version
stored it, which must keep its k-points and cutoff) is opened headless and saved; every file the
Save leaves in Inputs/ is compared with tests/apps/fixtures/decks/<label>/.

    DECK_REGEN_OUT=<dir> tests/apps/deck_regen_test.py   write the decks there
                                                         instead of comparing

Each Save may start at most SAVE_COMMANDS shell commands (the generator and
the input checker; #940: process starts are slow on Windows), counted from
the ECCE_RCOM_LOGMODE log.

Same installed tree, isolation and services as run_tests.py.  Exit 77 (skip)
without an install, Xvfb or the packaged QE and CP2K data (the rest still runs).
"""

import difflib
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
EXPECT = os.path.join(FIX, "decks")
ORCA = os.path.join(FIX, "calc-orca-water-ccpvdz")
# label, stored calculation, code to switch to ("" keeps the stored one)
CASES = [
    ("orca", ORCA, ""),
    ("g16", os.path.join(FIX, "calc-polar-h2o-g16"), ""),
    ("nwchem", os.path.join(FIX, "calc-water-opt"), ""),
    ("ecceqm", os.path.join(REPO, "tests", "ecceqm", "fixtures", "h2o-geometry"), ""),
    ("mopac", ORCA, "MOPAC"),
    ("xtb", ORCA, "xTB"),
    ("qe", ORCA, "QuantumESPRESSO"),
    ("cp2k", ORCA, "CP2K"),
    # After "qe": the same calculation as an earlier version stored it.
    ("qe-old", "qe", ""),
]


# Silicon in its primitive cell, for the codes that need a periodic structure.
SI = """title: si
type: crystal
num_atoms: 2
atom_info: symbol cart
lattice_vectors:
-2.715 0.0 2.715
0.0 2.715 2.715
-2.715 2.715 0.0
atom_list:
Si 0.0 0.0 0.0
Si -1.30 1.40 1.35
attr_list:
 0.000000   1   0   0   0
 0.000000   1   0   0   0
atom_type_list:
       14   2
       14   2
num_bonds: 0
bond_list:
"""
PERIODIC = ("qe", "cp2k")
# The stored decks are those of the packaged libraries (Debian:
# quantum-espresso-data-sssp, cp2k-data); without them there is no deck.
DATA = {"qe": "/usr/share/espresso/pseudo", "qe-old": "/usr/share/espresso/pseudo",
        "cp2k": "/usr/share/cp2k"}
notRun = [label for label in sorted(DATA) if not os.path.isdir(DATA[label])]
SAVE_COMMANDS = 2


def asStoredBefore349(calc):
    """Before k-points from the cell and recommended cutoffs (#349): a grid of
    4 4 4 and 30 Ry, the numbers that also stand under Automatic."""
    path = os.path.join(calc, "Parameters", "SetupParams")
    lines = open(path, errors="surrogateescape").read().splitlines(True)
    kept = []
    for line in lines:
        key, *rest = line.split("|")
        if key == "ES.Theory.PW.RecommendedCutoff":
            continue
        if key == "ES.Theory.PW.KPointScheme":
            rest[0] = "Monkhorst-Pack grid"
        # The third field: these were enabled, so they are given to the generator.
        if key.startswith("ES.Theory.PW.KPoints") or key == "ES.Theory.PW.EcutWfc":
            rest[2] = "1"
        kept.append("|".join([key] + rest))
    open(path, "w", errors="surrogateescape").write("".join(kept))
    return len(kept) == len(lines) - 1 and any("Monkhorst-Pack" in l for l in kept)


def saveCommands(log):
    """The RCommand commands logged while the Save button was handled."""
    lines = log.splitlines()
    done = [i for i, l in enumerate(lines)
            if l.startswith("ECCE_CALCED_SCRIPT: button save")]
    if not done:
        return None
    before = [i for i in range(done[0]) if lines[i].startswith("ECCE_CALCED_SCRIPT:")]
    first = before[-1] if before else 0
    return [l for l in lines[first:done[0]] if l.startswith("Command (")]


def decks(calc):
    inputs = os.path.join(calc, "Inputs")
    out = {}
    if os.path.isdir(inputs):
        for name in sorted(os.listdir(inputs)):
            path = os.path.join(inputs, name)
            if os.path.isfile(path):
                out[name] = open(path, "rb").read()
    return out


def lines(files):
    return [l for name in sorted(files)
            for l in files[name].decode("latin-1").splitlines(True)]


def main():
    def checkApp(display, name, results, verbose=False):
        folder = os.path.join(fixture.stateDir(), "deckregen-localdata")
        shutil.rmtree(folder, ignore_errors=True)
        project = os.path.join(folder, "users", "local", "p")
        os.makedirs(project)
        shutil.copy(cl.PROJECT_META, os.path.join(project, ".ecce-meta"))
        os.environ["ECCE_LOCAL_DATA"] = folder
        os.environ["ECCE_TEST_DIALOG_CLOSE"] = "2"
        os.environ["ECCE_TEST_DIALOG_ANSWER"] = "yes"
        os.environ["ECCE_RCOM_LOGMODE"] = "1"
        write = os.environ.get("DECK_REGEN_OUT")
        restorePrefs = fixture.settleUpgradeNotices()
        # Unasked, the code bar offers only ECCE's own programs; tick the switch targets.
        restoreCodes = fixture.showCodes(["ORCA", "Gaussian-16", "NWChem", "ECCE-QM"]
                                         + [code for _, _, code in CASES if code])
        try:
            for label, source, code in CASES:
                if label in notRun:
                    print("NOT RUN  %s: no %s" % (label, DATA[label]))
                    continue
                calc = os.path.join(project, label)
                old = source == "qe"
                shutil.copytree(os.path.join(project, source) if old else source, calc,
                                symlinks=True)
                shutil.rmtree(os.path.join(calc, "Inputs"), ignore_errors=True)
                os.makedirs(os.path.join(calc, "Inputs"))
                # Not run, so that Save is allowed to change it.
                meta = os.path.join(calc, ".ecce-meta")
                text = open(meta, errors="surrogateescape").read()
                text = re.sub(r"(ecce:state\t\t)[^\n]*", r"\g<1>Ready", text)
                open(meta, "w", errors="surrogateescape").write(text)
                if old:
                    sym.check(asStoredBefore349(calc),
                              "%s: the settings of an earlier version are in place" % label)
                if label in PERIODIC:
                    open(os.path.join(calc, "Parameters", "chemsys.mvm"), "w").write(SI)
                steps = ["wait 9000"]
                if code:
                    steps += ["code " + code, "wait 4000"]
                steps += ["button save", "wait 8000", "quit"]
                log = sym.scripted(display, "calced", "ECCE_CALCED_SCRIPT", steps,
                                   "file://" + calc + "/")
                got = decks(calc)
                cmds = saveCommands(log)
                sym.check(cmds is not None and len(cmds) <= SAVE_COMMANDS,
                          "%s: Save starts at most %d commands (%s)"
                          % (label, SAVE_COMMANDS,
                             "no Save" if cmds is None else len(cmds)),
                          "\n".join(cmds or []))
                sym.check(bool(got), "%s: Save wrote a deck" % label,
                          run_tests._tail(log, 30))
                if write:
                    for fname, data in got.items():
                        os.makedirs(os.path.join(write, label), exist_ok=True)
                        open(os.path.join(write, label, fname), "wb").write(data)
                    continue
                want = {}
                edir = os.path.join(EXPECT, label)
                if os.path.isdir(edir):
                    for fname in os.listdir(edir):
                        want[fname] = open(os.path.join(edir, fname), "rb").read()
                sym.check(got == want, "%s: the deck is the stored one (%s vs %s)"
                          % (label, sorted(got), sorted(want)),
                          "".join(difflib.unified_diff(lines(want), lines(got),
                                                       "stored", "written", n=0)))
        finally:
            restoreCodes()
            restorePrefs()
            for var in ("ECCE_LOCAL_DATA", "ECCE_TEST_DIALOG_CLOSE",
                        "ECCE_TEST_DIALOG_ANSWER", "ECCE_RCOM_LOGMODE"):
                os.environ.pop(var, None)
        if sym.failures:
            results.fail("deck-regen", "%d wrong: %s"
                         % (len(sym.failures), "; ".join(sym.failures)))
    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "calced"] + sys.argv[1:]
    status = run_tests.main()
    # All that ran is right, but not all ran: skipped, not passed.
    return 77 if status == 0 and notRun else status


if __name__ == "__main__":
    sys.exit(main())
