#!/usr/bin/env python3
"""
A series made from an editor-saved template is not "edited by hand" (#1376).

The template carries the fingerprint of the deck the editor saved; the copy's
new deck must record its own.  The script saves an ORCA template in the
editor, makes a series from it with ecce-series, opens the copy, turns Raman
on and saves with no ECCE_CALCED_HANDEDIT: no question may appear and the
deck must gain "Polar 1".  Then a line appended to the copy's deck is still
caught: Save with "keep" leaves it.

Same installed tree, isolation and services as run_tests.py.  Exit 77 (skip)
without an install or Xvfb.
"""

import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)

import apps       # noqa: E402
import fixture    # noqa: E402
import run_tests  # noqa: E402
import symmetry_find_test as sym  # noqa: E402
import calced_constraints_line_test as cl  # noqa: E402

MARK = "# EDITED BY HAND\n"


def deck(calc):
    inputs = os.path.join(calc, "Inputs")
    names = sorted(f for f in os.listdir(inputs) if f.endswith(".orcain")) \
        if os.path.isdir(inputs) else []
    return os.path.join(inputs, names[0]) if names else None


def main():
    def checkApp(display, name, results, verbose=False):
        folder = os.path.join(fixture.stateDir(), "seriesedit-localdata")
        shutil.rmtree(folder, ignore_errors=True)
        project = os.path.join(folder, "users", "local", "p")
        os.makedirs(project)
        shutil.copy(cl.PROJECT_META, os.path.join(project, ".ecce-meta"))
        os.environ["ECCE_LOCAL_DATA"] = folder
        restorePrefs = fixture.settleUpgradeNotices()
        try:
            tpl = cl.makeCalc(project, "tpl", os.path.join(cl.FIX, "calc-orca-water-ccpvdz"))
            os.makedirs(os.path.join(tpl, "Inputs"), exist_ok=True)

            def edit(calc, steps, answer=None):
                if answer:
                    os.environ["ECCE_CALCED_HANDEDIT"] = answer
                try:
                    return sym.scripted(display, "calced", "ECCE_CALCED_SCRIPT",
                                        ["wait 9000"] + steps + ["wait 6000", "quit"],
                                        "file://" + calc + "/")
                finally:
                    os.environ.pop("ECCE_CALCED_HANDEDIT", None)

            def read(calc):
                path = deck(calc)
                return open(path, errors="replace").read() if path else None

            # The editor saves the template: its fingerprint is now stored.
            edit(tpl, ["runtype Vibration", "wait 3000", "button save"])
            sym.check(read(tpl) is not None, "the editor saved the template's deck")

            exe = os.path.join(apps.INSTALL, "bin", "ecce-series")
            if not os.access(exe, os.X_OK):
                exe = os.path.join(REPO, ".inst", "bin", "ecce-series")
            folder = os.path.join(project, "ser")
            os.makedirs(folder)
            shutil.copy(cl.PROJECT_META, os.path.join(folder, ".ecce-meta"))
            xyz = os.path.join(fixture.stateDir(), "ser.xyz")
            with open(xyz, "w") as h:
                h.write("3\nwater\nO 0 0 0.12\nH 0 0.76 -0.48\nH 0 -0.76 -0.48\n")
            r = subprocess.run([exe, tpl, folder, xyz], capture_output=True,
                               text=True, timeout=300)
            sym.check(r.returncode == 0, "ecce-series exits 0", r.stdout + r.stderr)
            copy = os.path.join(folder, "ser")
            made = read(copy)
            sym.check(made is not None and "Polar 1" not in made,
                      "the series made a deck without Raman")

            # No answer variable: a question would block the script.
            log = edit(copy, ["ready", "gui ES.Runtype.Vibration.UseRaman 1",
                              "button save"])
            now = read(copy)
            sym.check(now is not None and "Polar 1" in now,
                      "Save after a series copy writes the new deck (Polar 1)",
                      run_tests._tail(log, 30))

            edited = now + MARK
            with open(deck(copy), "w") as h:
                h.write(edited)
            edit(copy, ["ready", "gui ES.Runtype.Vibration.UseRaman 0",
                        "button save"], "keep")
            sym.check(read(copy) == edited, "a real hand edit is still kept")
        finally:
            restorePrefs()
            os.environ.pop("ECCE_LOCAL_DATA", None)
        if sym.failures:
            results.fail("calced-series-not-edited", "%d wrong: %s"
                         % (len(sym.failures), "; ".join(sym.failures)))
    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "calced"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
