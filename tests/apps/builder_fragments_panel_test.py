#!/usr/bin/env python3
"""Tools > Fragments (#252): fragments made, edited, undone, saved and shown.

ECCE_FRAGMENTS_SHOTS=FOLDER also writes fragments-panel.png there.
"""
import os
from pathlib import Path
import re
import shutil
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

import builder_counterpoise_test as cp
import fixture
import pbc_ux_test
import run_tests

check = cp.check

#  [Cu2Cl6]2-: two coppers, then the three chlorides given to each.
ATOMS = ["Cu -1.70 0 0", "Cu 1.70 0 0",
         "Cl 0 1.45 0", "Cl -3.00 1.80 0", "Cl -3.00 -1.80 0",
         "Cl 0 -1.45 0", "Cl 3.00 1.80 0", "Cl 3.00 -1.80 0"]
BONDS = [(1, 3), (1, 4), (1, 5), (2, 6), (2, 7), (2, 8)]


def steps(*commands):
    """Each command, then what the panel shows after it."""
    out = []
    for c in commands:
        out += [c, "wait 600", "fragmentpanel state"]
    return out


def states(log):
    return re.findall(r"BUILDER: fragmentpanel (shown=\d new=.*)", log)


def wants(found, n, what, *texts):
    line = found[n] if n < len(found) else "(no line)"
    check(all(t in line for t in texts), what, "wanted %s in: %s" % (texts, line))


def editCase(display, dimer):
    log = cp.scripted(display, dimer, ["framesize 1366 768"] + steps(
        "fragmentpanel show", "select 1 3 4 5", "fragmentpanel new",
        "fragmentpanel down 1 1", "select 2 6 7 8", "fragmentpanel new",
        "fragmentpanel charge 1 -1", "fragmentpanel charge 2 -1",
        "fragmentpanel down 2 1", "undo", "redo", "fragmentpanel remove 1", "undo") +
        ["select 0", "fragmentpanel atoms 1", "wait 300", "selection",
         "save", "wait 2500", "fragmentpanel hide", "wait 300", "fragmentpanel state"],
        "fragments-edit")
    s = states(log)
    check(len(s) == 14, "every step reports the panel (%d)" % len(s), log[-3000:])
    wants(s, 0, "opened from the menu, nothing selected", "shown=1 new=0 editable=1", "text=Select")
    wants(s, 1, "a selection enables the button", "new=1")
    wants(s, 2, "the selection is fragment 1, the others are named",
          "[1: 4 atoms charge 0 mult 1 down=0]", "text=4 atoms are in no fragment.")
    check(re.search(r"fragmentpanel down 1 1: FAIL", log) is not None,
          "spin down is greyed without unpaired electrons", log[-3000:])
    wants(s, 5, "fragment 2; the charges do not add up",
          "[2: 4 atoms charge 0 mult 1", "add up to 0")
    wants(s, 6, "the multiplicity follows the charge", "[1: 4 atoms charge -1 mult 2 down=1]")
    wants(s, 7, "two spins up are not the singlet asked for", "unpaired electrons")
    wants(s, 8, "one spin down adds up", "[2: 4 atoms charge -1 mult -2 down=1]")
    check(len(s) > 8 and s[8].rstrip().endswith("text="), "no remark is left", s[8:9])
    wants(s, 9, "Undo takes the spin back", "[2: 4 atoms charge -1 mult 2 ")
    wants(s, 10, "Redo turns it again", "[2: 4 atoms charge -1 mult -2 ")
    check(len(s) > 11 and "[1:" not in s[11] and "4 atoms are in no fragment" in s[11],
          "a removed fragment leaves its atoms", s[11:12])
    wants(s, 12, "Undo brings the fragment back", "[1: 4 atoms charge -1 mult 2 ")
    wants(s, 13, "the same menu item hides the panel", "shown=0")
    check(re.search(r"selection atoms=4 .*drawn=4", log) is not None,
          "a click on the atoms of a row selects them", log[-3000:])
    check(all("cut=0 " in line for line in s[:13]), "no row is cut at 1366 x 768",
          "\n".join(s))
    stored = (dimer / "Parameters" / "chemsys.mvm").read_text()
    check(re.search(r"fragment_states: 2\s+1 -1 2\s+2 -1 -2\s", stored) is not None,
          "Save stores the fragments", stored)


def oldLayoutCase(display, dimer):
    """A layout saved before the panel existed has no entry for it."""
    ini = Path(fixture.stateHome()) / ".ECCE" / "wxbuilder.ini"
    lines = ini.read_text(errors="replace").splitlines(True)
    kept = [l for l in lines if not l.startswith("Fragments=")]
    check(len(kept) < len(lines), "the panel's place is saved with the layout", str(ini))
    ini.write_text("".join(kept))
    log = cp.scripted(display, dimer, ["fragmentpanel state"] +
                      steps("fragmentpanel show"), "fragments-old-layout")
    s = states(log)
    wants(s, 0, "with an older layout the panel starts hidden", "shown=0")
    wants(s, 1, "and opens with the stored fragments", "shown=1",
          "[1: 4 atoms charge -1 mult 2 ", "[2: 4 atoms charge -1 mult -2 ", "cut=0 ")


def readOnlyCase(display, dimer):
    done = dimer.parent / "copper-done"
    shutil.copytree(dimer, done)
    meta = done / ".ecce-meta"
    meta.write_text(re.sub(r"(ecce:state\t\t)\S+", r"\1Complete", meta.read_text()))
    log = cp.scripted(display, done, steps("fragmentpanel show", "select 1") +
                      ["fragmentpanel charge 1 0", "select 0", "fragmentpanel atoms 2",
                       "wait 300", "selection"], "fragments-read-only")
    s = states(log)
    wants(s, 1, "a finished calculation shows its fragments, all greyed",
          "new=0 editable=0", "[2: 4 atoms charge -1 mult -2 down=0]", "no longer be changed")
    check(re.search(r"fragmentpanel charge 1 0: FAIL", log) is not None,
          "and refuses a change", log[-3000:])
    check("selection atoms=4 " in log, "its atoms can still be selected", log[-3000:])


def main():
    def check_app(display, name, results, verbose=False):
        base = Path(fixture.stateDir()) / "fragments-localdata"
        project = base / "users" / "local" / "p"
        project.mkdir(parents=True)
        (project / ".ecce-meta").write_text(
            ".\thttp://www.emsl.pnl.gov/ecce:contenttype\t\tecceProject\n")
        dimer = project / "copper-dimer"
        cp.make_calculation(dimer, ATOMS, BONDS, -2)
        os.environ["ECCE_LOCAL_DATA"] = str(base)
        restore = fixture.settleUpgradeNotices()
        try:
            editCase(display, dimer)
            oldLayoutCase(display, dimer)
            readOnlyCase(display, dimer)
            shots = os.environ.get("ECCE_FRAGMENTS_SHOTS")
            # xshot is ImageMagick's import; not every test machine has it.
            if shots and not shutil.which("import"):
                print("  no picture: ImageMagick is not installed")
            elif shots:
                os.makedirs(shots, exist_ok=True)
                picture = os.path.join(shots, "fragments-panel.png")
                pbc_ux_test.runScene(
                    display, "fragments-shot",
                    ["windowsize 1366 768", "toolmenu Fragments on", "hold 2",
                     "xshot " + picture],
                    dimer.as_uri() + "/", ("-context", dimer.as_uri() + "/"))
                check(os.path.exists(picture), "picture written: " + picture)
        finally:
            restore()
            os.environ.pop("ECCE_LOCAL_DATA", None)
        if cp.failures:
            results.fail("builder-fragments-panel", "; ".join(cp.failures))

    run_tests.checkApp = check_app
    sys.argv = [sys.argv[0], "--app", "builder"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    raise SystemExit(main())
