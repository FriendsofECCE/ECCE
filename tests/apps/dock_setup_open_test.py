#!/usr/bin/env python3
"""Docking set-up (New > Docking (Vina)) Open File... buttons (#1399), through the
Organizer hook `docksetup show|file|open|split|info`.

In an empty project: open 1iep.pdb as receptor and benzoate.sdf as ligand (each must
be named in its picker and Create must be enabled); then a PDB holding protein and
ligand, answered Yes, must give <stem>-receptor and <stem>-ligand in the pickers.
The same entry as a PDBx/mmCIF, the RCSB's default download, must split the same
way (#1415).  Neither the Organizer nor the dialog may print a Gtk-CRITICAL (#1400).

    tests/apps/dock_setup_open_test.py     own Xvfb, services, local data

Same installed tree, isolation and services as run_tests.py (ECCE_TEST_HOME,
ECCE_TEST_WRAPPERS). Exit 77 (skip) without an install or Xvfb.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps       # noqa: E402
import isolate    # noqa: E402
import xdisplay   # noqa: E402

SKIP = 77
FIX = os.path.join(HERE, "fixtures")
PROJECT_META = os.path.join(HERE, "..", "..", "tools", "screenshots", "data",
                            "project.ecce-meta")
failures = []


def check(ok, what, log=""):
    print("  %s %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        failures.append(what)
        print("\n".join("      | " + l[-300:] for l in log.splitlines()[-15:]))


FIXT = os.path.join(HERE, "..", "dock", "fixtures")


def main():
    if not os.path.exists(os.path.join(apps.WRAPPERS, "ecce-organizer")):
        print("SKIP: no ecce-organizer under %s" % apps.WRAPPERS)
        return SKIP
    if not shutil.which("Xvfb"):
        print("SKIP: no Xvfb")
        return SKIP
    try:
        settings = isolate.apply(apps.INSTALL)
    except isolate.IsolationError as exc:
        print("refusing to run: %s" % exc)
        return 1
    print(isolate.describe(settings), flush=True)
    os.environ["ECCE_NO_REAP"] = "1"
    os.environ["GTK_THEME"] = "Adwaita"
    os.environ.pop("DISPLAY", None)
    work = tempfile.mkdtemp(prefix="docksetupopen-", dir=os.environ.get("ECCE_REALUSERHOME"))
    data = os.path.join(work, "data")
    project = os.path.join(data, "users", "local", "p")
    os.makedirs(project)
    shutil.copy(PROJECT_META, os.path.join(project, ".ecce-meta"))
    os.environ["ECCE_LOCAL_DATA"] = data
    os.environ["ECCE_TEST_ORGANIZER_NOLAUNCH"] = "1"
    cmds = os.path.join(work, "dock.commands")
    pdb = os.path.abspath(os.path.join(FIXT, "1iep.pdb"))
    sdf = os.path.abspath(os.path.join(FIXT, "benzoate.sdf"))
    cif = os.path.abspath(os.path.join(HERE, "..", "fixtures", "mmcif", "1iep.cif"))
    salt = os.path.abspath(os.path.join(HERE, "..", "fixtures", "cif", "nacl.cif"))
    open(cmds, "w").write("docksetup show file://%s\n" % project)

    def drive(_display):
        time.sleep(15)
        steps = ["docksetup split no", "docksetup copies yes",
                 "docksetup file " + pdb, "docksetup open receptor",
                 "docksetup file " + sdf, "docksetup open ligand",
                 # the same file again: it must not be stored a second time
                 "docksetup file " + sdf, "docksetup open ligand",
                 "docksetup info",
                 "docksetup split yes",
                 "docksetup file " + pdb, "docksetup open receptor",
                 "docksetup info",
                 "docksetup file " + cif, "docksetup open receptor",
                 "docksetup info",
                 # Each button must run its own side, whatever came before: a
                 # non-protein opened beside Receptor is the receptor, and a
                 # complex opened there is split, not refused (#1441).
                 "docksetup file " + salt, "docksetup open receptor",
                 "docksetup info",
                 "docksetup split yes", "docksetup copies no",
                 "docksetup file " + pdb, "docksetup open receptor",
                 "docksetup info", "answer cancel"]
        for step in steps:
            open(cmds, "a").write(step + "\n")
            time.sleep(3)
        time.sleep(3)

    with xdisplay.Display() as display:
        subprocess.run([os.path.join(apps.INSTALL, "bin", "ecce-gateway-start")],
                       env=display.env(), timeout=180)
        try:
            result = apps.run(display, "organizer", windowTimeout=60, settle=10,
                              env={"ECCE_TEST_ORGANIZER": cmds}, inspect=drive)
        finally:
            subprocess.run([os.path.join(apps.INSTALL, "bin", "ecce-gateway-stop")],
                           env=display.env(), timeout=120)
    log = result.log or ""
    check(not result.crashed, "the Organizer did not crash", log)
    check("docksetup open receptor: receptor=1iep ligand=- items=1 ok=0" in log,
          "Open File... for the receptor names 1iep in its picker, Create still off", log)
    check("docksetup open ligand: receptor=1iep ligand=benzoate items=2 ok=1" in log,
          "Open File... for the ligand names benzoate, and Create is enabled", log)
    check("docksetup info: receptor=1iep ligand=benzoate items=2 ok=1" in log,
          "opening the same file twice does not store it twice (#1416)", log)
    check("docksetup info: receptor=1iep-receptor ligand=1iep-ligand items=4 ok=1" in log,
          "a protein-and-ligand PDB, answered Yes, fills both pickers", log)
    # 1IEP holds imatinib in both chains: answered Yes the other copy is left
    # out of the receptor, answered No at the end it stays, and the receptor is
    # bigger by that copy's atoms (#1444).
    dropped = re.search(r"docksetup info: receptor=1iep-receptor ligand=1iep-ligand "
                        r"items=4 ok=1 ratoms=(\d+)", log)
    kept = re.search(r"docksetup info: receptor=1iep-receptor-3 .*ratoms=(\d+)", log)
    #  Exactly imatinib's 37 atoms, not "fewer atoms": a filter that removed
    #  a water or half a residue would pass a mere inequality.
    check(kept is not None and dropped is not None and
          int(kept.group(1)) - int(dropped.group(1)) == 37,
          "the other copy of the ligand (37 atoms) goes when asked and stays "
          "when not (#1444)",
          "%s vs %s | %s" % (kept.group(1) if kept else "-",
                             dropped.group(1) if dropped else "-", log))
    #  37 is imatinib's own atom count: no water (3), chloride (1) or part of
    #  a residue can make that difference, so the number names the molecule.
    # The mmCIF of the same entry: the second pair is named -2 because the first
    # is already there, which is also the proof that it was read, not refused.
    check("docksetup info: receptor=1iep-receptor-2 ligand=1iep-ligand-2 items=6 ok=1" in log,
          "the same entry as a PDBx/mmCIF splits the same way (#1415)", log)
    check("docksetup info: receptor=nacl ligand=1iep-ligand-2 items=7 ok=1" in log,
          "a non-protein opened beside Receptor is the receptor, not the ligand "
          "(#1441)", log)
    check("docksetup info: receptor=1iep-receptor-3 ligand=1iep-ligand-3 items=9 ok=1"
          in log,
          "a complex opened beside Receptor after that is still split (#1441)", log)
    # An empty wxBitmapComboBox is measured with gtk_combo_box_text_insert(),
    # which it is not built for (#1400).
    critical = [l for l in log.splitlines() if "-CRITICAL" in l]
    check(log and not critical,
          "no GTK/GLib CRITICAL from the Organizer or the set-up dialog",
          "\n".join(critical))
    # Cancel must leave the project as it was: six structures were stored to
    # fill the pickers, and none of them may survive the Cancel (#1416).
    left = sorted(e for e in os.listdir(project) if not e.startswith("."))
    check(not left, "Cancel leaves no structure behind in the project (#1416)",
          "left: " + ", ".join(left))
    shutil.rmtree(work, ignore_errors=True)
    print("FAILED: " + ", ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
