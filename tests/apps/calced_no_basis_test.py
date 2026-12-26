#!/usr/bin/env python3
"""
The Calculation Editor on a calculation that has no basisSetDocument property.

The property is what names the calculation's basis set document; a hand-edited
or damaged calculation can lack it.  Opening such a calculation used to end in
"Unhandled unknown exception" and no window.  It must open and say, as for a
new calculation, that a basis set still has to be chosen.

An ORCA -3c composite must be ready without one.

Local data mode, a Gaussian-16 calculation made by tests/filedsi/resourceTest;
the property is deleted from its .ecce-meta, and the editor is driven with
ECCE_CALCED_SCRIPT ("info").  A control with the property present must say the
same thing, so the check is about the missing property and nothing else.

Same installed tree, isolation and services as run_tests.py (ECCE_TEST_HOME,
ECCE_TEST_WRAPPERS).  Exit 77 (skip) without an install or Xvfb.
"""

import getpass
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import fixture    # noqa: E402
import resource_helper  # noqa: E402
import run_tests  # noqa: E402
import symmetry_find_test as sym  # noqa: E402

CALC = "proj-g16/w-c2v"
WANT = "Not ready: choose a basis set"


def dropBasisProperty(calcdir):
    """Delete the calculation's basisSetDocument record; True if it was there.

    A directory's own properties are in its .ecce-meta under the name "."."""
    sidecar = os.path.join(calcdir, ".ecce-meta")
    with open(sidecar, errors="surrogateescape") as handle:
        lines = handle.read().split("\n")
    keep = [l for l in lines
            if not (l.split("\t")[0] == "."
                    and l.split("\t")[1:2] and l.split("\t")[1].endswith(":basisSetDocument"))]
    with open(sidecar, "w", errors="surrogateescape") as handle:
        handle.write("\n".join(keep))
    return len(keep) != len(lines)


def runCase(display, folder, label):
    calcdir = os.path.join(folder, "users", "local", CALC)
    url = "file://" + calcdir + "/"
    log = sym.scripted(display, "calced", "ECCE_CALCED_SCRIPT",
                       ["wait 3000", "ready", "info", "quit"], url)
    sym.check("Unhandled" not in log, "%s: the editor opens" % label,
              run_tests._tail(log, 15))
    sym.check("CALCED: formula=" in log, "%s: the editor shows the molecule" % label,
              run_tests._tail(log, 15))
    sym.check("outline=none,basis" in log, "%s: the Basis Set box is outlined, "
              "the Chemical System box is not" % label, run_tests._tail(log, 15))
    sym.check(WANT in log, "%s: it says a basis set must be chosen" % label,
              run_tests._tail(log, 15))


def readyWithSavedTheory(display, folder):
    """A calculation that already holds theory values starts no theory
    dialog; the script's "ready" must still pass instead of waiting forever."""
    calcdir = os.path.join(folder, "users", "local", CALC)
    params = os.path.join(calcdir, "Parameters")
    os.makedirs(params, exist_ok=True)
    with open(os.path.join(params, "SetupParams"), "a") as handle:
        handle.write("ES.Theory.SCF.Direct|1||1|1|toggle_input\n")
    log = sym.scripted(display, "calced", "ECCE_CALCED_SCRIPT",
                       ["wait 3000", "ready", "info", "quit"], "file://" + calcdir + "/")
    sym.check("ECCE_CALCED_SCRIPT: ready: ok" in log and "CALCED: formula=" in log,
              "saved theory values: ready passes", run_tests._tail(log, 15))


def compositeMethod(display, folder):
    """An ORCA -3c composite brings its own basis set: ready without one, for
    every run type, and a method without one asks for it again."""
    user = os.path.join(folder, "users", "local")
    xyz = os.path.join(folder, "water.xyz")
    with open(xyz, "w") as handle:
        handle.write("3\nwater\nO 0 0 0\nH 0 0.76 0.59\nH 0 -0.76 0.59\n")
    done = subprocess.run([resource_helper.path(), "qst", user, "w-orca=" + xyz],
                          env=dict(os.environ, ECCE_HOME=sym.apps.INSTALL,
                                   ECCE_REALUSER=getpass.getuser(),
                                   ECCE_NO_MESSAGING="1", ECCE_QST_CODE="ORCA"),
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    if done.returncode != 0:
        sym.check(False, "ORCA calculation made", done.stdout.decode()[-1500:])
        return
    url = "file://" + os.path.join(user, "proj-qst/w-orca") + "/"
    functional = "gui ES.Theory.DFT.XCFunctionals "
    steps = ["wait 3000", "theory RDFT", "wait 4000", "ready"]
    states = []
    for functional_name, more in (("PBE", []), ("HF-3c", []),
                                  ("r2SCAN-3c", ["runtype Geometry", "wait 3000"]),
                                  ("PBE", []),
                                  ("PBE", ["basis def2-SVP", "wait 1000"]),
                                  ("B97-3c", []), ("PBE", [])):
        states.append(functional_name)
        steps += more + [functional + functional_name, "wait 1000", "basisfits", "info"]
    log = sym.scripted(display, "calced", "ECCE_CALCED_SCRIPT", steps + ["quit"], url)
    names = re.findall(r"CALCED: basisfits name=(.*?) misplaced:", log)
    asks = [WANT in line for line in re.findall(r"CALCED: notready=(.*)", log)]
    sym.check(asks == [True, False, False, True, False, False, True],
              "composites are ready without a basis set, PBE is not: %s" % asks,
              run_tests._tail(log, 25))
    sym.check([n for n in names if n.startswith("Own basis set of ")] ==
              ["Own basis set of HF-3c", "Own basis set of r2SCAN-3c",
               "Own basis set of B97-3c"],
              "the Basis Set box names the method's own basis set: %s" % names)
    # The library may write the name in lower case.
    sym.check("b97-3c uses its own basis set; def2-svp is not used" in log.lower(), "it says that the chosen set is not used",
              run_tests._tail(log, 25))


def main():
    def checkApp(display, name, results, verbose=False):
        folder = os.path.join(fixture.stateDir(), "nobasis-localdata")
        problem = sym.makeCalculations(folder)
        if problem:
            results.fail("calced-no-basis", "calculations not made:\n" + problem)
            return
        os.environ["ECCE_LOCAL_DATA"] = folder
        restorePrefs = fixture.settleUpgradeNotices()
        try:
            runCase(display, folder, "with the property")
            removed = dropBasisProperty(os.path.join(folder, "users", "local", CALC))
            sym.check(removed, "the fixture had a basisSetDocument property to remove")
            runCase(display, folder, "property missing")
            readyWithSavedTheory(display, folder)
            compositeMethod(display, folder)
        finally:
            restorePrefs()
            os.environ.pop("ECCE_LOCAL_DATA", None)
        if sym.failures:
            results.fail("calced-no-basis", "%d wrong: %s"
                         % (len(sym.failures), "; ".join(sym.failures)))
    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "calced"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
