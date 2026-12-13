#!/usr/bin/env python3
"""
The Poses panel takes the ligand from the run's own deck (#1409).

The shipped docking examples carry no Ligand atoms field, so the panel used
to re-derive the ligand from pose 1 by distance: a tight contact or a metal
ion there fuses the ligand into the receptor, which silently disables the
pocket view, the ligand thumbnails, the ligand RMSD and the contacts.  The
answer is in the stored deck (`#| LIGAND_ATOMS=`), which the Builder already
reads for the box.

Each shipped example is opened in the Builder and asked `poses ligand`: the
atoms must be the deck's, by the deck's route, and the note under the table
must not carry the "guessed from the poses" caveat.

Same installed tree, isolation and services as run_tests.py (ECCE_TEST_HOME,
ECCE_TEST_WRAPPERS).  Exit 77 (skip) without an install, Xvfb or the examples.
"""
import os
import re
import shutil
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)

import run_tests          # noqa: E402
import symmetry_find_test as sym  # noqa: E402
from ecceqm_builder_test import installLocal   # noqa: E402

EXAMPLES = os.path.join(REPO, "data", "client", "examples", "docking")

failures = []


def check(ok, what, detail=""):
    print("%s  %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        failures.append(what)
        if detail:
            print(detail)


def examples():
    """{calculation name: (stored directory, the deck's LIGAND_ATOMS)}."""
    found = {}
    if not os.path.isdir(EXAMPLES):
        return found
    for entry in sorted(os.listdir(EXAMPLES)):
        stored = os.path.join(EXAMPLES, entry, "stored")
        if not os.path.isdir(stored):
            continue
        for calc in sorted(os.listdir(stored)):
            deck = os.path.join(stored, calc, "Inputs", "vina.vinain")
            if not os.path.exists(deck):
                continue
            m = re.search(r"^#\| LIGAND_ATOMS=(\S+)", open(deck).read(), re.M)
            if m:
                found[calc] = (os.path.join(stored, calc), m.group(1))
    return found


def run(display):
    sets = examples()
    if not sets:
        print("SKIP: no shipped docking example with a stored deck")
        return
    data = tempfile.mkdtemp(prefix="ecce-poses-ligand-")
    try:
        urls = installLocal(data, dict((n, d) for n, (d, _s) in sets.items()))
        os.environ["ECCE_LOCAL_DATA"] = data
        for name, (_dir, spec) in sets.items():
            log = sym.scripted(display, "builder", "ECCE_BUILDER_SCRIPT",
                               ["wait 12000", "poses ligand", "poses select 1",
                                "wait 2000", "poses refnote", "quit"],
                               urls[name],
                               env={"ECCE_OPEN_PANEL": "Poses",
                                    "ECCE_PANEL_MODE": "detail"})
            m = re.search(r"poses ligand: (.*)", log)
            got = m.group(1).strip() if m else ""
            check(got == "atoms=%s route=stored deck" % spec,
                  "%s: the ligand is the deck's %s (got '%s')" % (name, spec, got),
                  run_tests._tail(log, 12))
            note = re.search(r"poses refnote: (.*)", log)
            check(note is not None and "guessed from the poses" not in note.group(1),
                  "%s: the note makes no guessed-ligand caveat" % name,
                  run_tests._tail(log, 12))
    finally:
        os.environ.pop("ECCE_LOCAL_DATA", None)
        shutil.rmtree(data, ignore_errors=True)


def main():
    def checkApp(display, name, results, verbose=False):
        run(display)
        if failures:
            results.fail("poses-ligand-deck",
                         "Poses ligand: %s" % "; ".join(failures))
    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "builder"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
