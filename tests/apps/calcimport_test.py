#!/usr/bin/env python3
"""
Organizer > File > Import Calculation from Output File, without the dialog.

The Organizer's ECCE_TEST_CALCIMPORT hook imports a given file into a
project "calcimport-test" in the user's home and prints the outcome.
Outputs of codes with an importer must be imported as that code; outputs
of codes without one (GROMACS) must be refused
with "Unrecognized output file format".  An imported calculation must be
selected in the tree afterwards, and Reset for Rerun on it must be refused
(ECCE_TEST_RESETIMPORTED) with a message, leaving it imported.

Same installed tree, isolation and services as run_tests.py (ECCE_TEST_HOME,
ECCE_TEST_WRAPPERS).  Exit 77 (skip) without an install or Xvfb.
"""

import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps       # noqa: E402
import fixture    # noqa: E402
import run_tests  # noqa: E402

DATA = os.path.join(HERE, "..", "parsers", "fixtures")

# file -> code it must be imported as, or None for "refused"
CASES = [
    ("nwchem/h2o_opt_stdout.out", "NWChem"),
    ("gaussian-16/co_freq.log", "Gaussian-16"),
    ("orca/h2o_sym.out", "ORCA"),
    # def2-SVPD (a diffuse set, absent from the name map before #981),
    # UseSym, ORCA 6.1.1, orbital energies truncated to 10 virtuals
    ("orca/h2o_svpd_sym.out", "ORCA"),
    ("mopac/ch4_opt.out", "MOPAC"),
    # run outside ECCE: geometry, orbitals, charges and modes from the files
    # beside the output
    ("xtb/external/h2o_ohess/h2o_ohess.out", "xTB"),
    # eprint trace with the program's stdout beside it
    ("../../../data/client/examples/getting-started/nwchem-methane/"
     "methane.eprint", "NWChem"),
    ("gromacs/water_md.log", None),
    ("qe/h2o_gamma.pwout", "QuantumESPRESSO"),
    ("qe/si_vcrelax.pwout", "QuantumESPRESSO"),
]

# Stored values read back after the job store ran (ECCE_TEST_IMPORTREPORT);
# the expected ones come from the output text (Auto-detected point group,
# Multiplicity, def2-SVP, no ECP), not from the importer.
STORED = {"orca/h2o_sym.out": (r"pointgroup C2v multiplicity 1 basis "
                               r"'def2-svp' ecp '' spherical yes"),
          # 39 functions is ORCA's count; the short ORBSYM is kept as the
          # sign that the job used symmetry (#981).
          "orca/h2o_svpd_sym.out": (r"pointgroup C2v multiplicity 1 basis "
                                    r"'def2-svpd' ecp '' spherical yes"
                                    r"(.|\n)*functions 39 "
                                    r"(.|\n)*ECCE_TEST_IMPORTREPORT: mo 1 orbsym 1")}

# The NWChem trace imported with methane.out beside it stores the stdout as
# its primary output and has a progress record from it.
METHANE = "nwchem-methane/methane.eprint"
COMPANION = (r"ECCE_TEST_IMPORTREPORT: output 'methane\.out' progress 1")
# The eprint's MO coefficients have 3 decimals, which fail the results.h5
# orbital checks; the full-precision vectors come from nwchem.movecs beside it.
H5CHECKS = re.compile(r"results\.h5 stored; checks (\w+)")


def methaneRunLog():
    """The imported methane's stored run log, or None."""
    root = os.path.join(fixture.stateDir(), "htdocs", "Ecce", "users")
    for top, _dirs, files in os.walk(root):
        if "/calcimport-test/" not in top + "/":
            continue
        for f in files:
            if f.endswith(".ecce_run_log"):
                text = open(os.path.join(top, f), errors="replace").read()
                if H5CHECKS.search(text) and "methane" in text:
                    return text
    return None


# Results that a File= entry of the .desc reads from the whole standard
# output: an import has it under a name of its own.
WHOLEOUT = {"orca/h2o_sym.out": "BONDORDER", METHANE: "EGIBBS"}


def wholeoutMissing(name):
    """The WHOLEOUT property the import of this case did not store, or None."""
    for case, key in WHOLEOUT.items():
        if not name.endswith(case):
            continue
        calc = os.path.splitext(os.path.basename(case))[0]
        root = os.path.join(fixture.stateDir(), "htdocs", "Ecce", "users")
        for top, _dirs, files in os.walk(root):
            if os.path.basename(top) == "Props" and key in files and \
                    "/calcimport-test/" + calc in top:
                return None
        return key
    return None


def methaneChecks():
    """The results.h5 line of the imported methane's stored run log."""
    m = H5CHECKS.search(methaneRunLog() or "")
    return m.group(0) if m else None


def methaneWhy():
    """The run log lines that say whether nwchem.movecs reached results.h5."""
    text = methaneRunLog()
    if text is None:
        return "no stored run log for the methane import"
    lines = [l for l in text.splitlines()
             if "movecs" in l or "MsgSendFile" in l or "results.h5" in l
             or "copy" in l.lower()]
    return "\n".join(lines) or "no movecs or results.h5 lines in the run log"

failures = []


def resetCheck(log):
    """Run Mgmt > Reset for Rerun on the imported calculation (the hook
    ECCE_TEST_RESETIMPORTED) must be refused with the explanation, and
    leave the calculation Loaded.  Returns a problem string or None."""
    if not re.search(r"ECCE_TEST_RESETIMPORTED: refused 1: Imported results "
                     r"cannot be reset.*New from This > Duplicate", log):
        return "Reset for Rerun on an imported calculation gave no message"
    if "ECCE_TEST_RESETIMPORTED: state after Loaded" not in log:
        return "imported calculation was reset"
    return None


def check(display, name, expected):
    os.environ["ECCE_TEST_RESETIMPORTED"] = "1"
    os.environ["ECCE_TEST_IMPORTREPORT"] = "1"
    os.environ["ECCE_TEST_CALCIMPORT"] = os.path.abspath(
        os.path.join(DATA, name))
    authPath = fixture.authFile(
        os.path.join(fixture.stateHome(), ".ECCE", "auth.pipe"),
        user=fixture.realUser())
    # An upper bound: the Organizer exits once the job store has ended
    # (the hook waits up to 600 s for it, #1364).
    result = apps.run(display, "organizer", args=("-pipe", authPath),
                      windowTimeout=60, settle=660)
    log = result.log or ""
    done = re.search(r"ECCE_TEST_CALCIMPORT: (\w+), code (\S+): (.*)", log)
    if result.crashed:
        problem = "CRASHED (%s)" % result.signalName
    elif not done:
        problem = "never finished the import"
    elif expected is None and not (done.group(1) == "refused" and
                                   "Unrecognized output file format"
                                   in done.group(3)):
        problem = "not refused: " + done.group(0)
    elif expected is not None and (done.group(1) != "imported" or
                                   done.group(2) != expected):
        problem = "expected %s: %s" % (expected, done.group(0))
    elif name in STORED and not re.search(
            r"ECCE_TEST_IMPORTREPORT: state \d+ " + STORED[name], log):
        problem = "stored metadata wrong: " + " | ".join(
            l for l in log.splitlines() if "IMPORTREPORT" in l)
    elif name.endswith(METHANE) and not re.search(COMPANION, log):
        problem = "companion stdout not stored / no progress: " + " | ".join(
            l for l in log.splitlines() if "IMPORTREPORT" in l)
    elif name.endswith(METHANE) and "checks passed" not in (methaneChecks() or ""):
        problem = "orbital checks not passed: %s\n%s" % (methaneChecks(),
                                                          methaneWhy())
    elif wholeoutMissing(name):
        problem = "%s, read from the whole output, not stored" % wholeoutMissing(name)
    elif expected is not None and resetCheck(log):
        problem = resetCheck(log)
    elif expected is not None and not re.search(
            r"ECCE_TEST_CALCIMPORT: selected \S*/calcimport-test/[^/\s]+\s",
            log):
        # The tree must move to the new calculation, not stay on the
        # folder that was selected before.
        problem = "imported calculation not selected in the tree"
    else:
        print("ok    %s: %s" % (name, done.group(0)))
        return
    failures.append(name)
    print("FAIL  %s: %s\n%s" % (name, problem, run_tests._tail(log, 20)))


def main():
    # Reuse run_tests.main() for isolation, Xvfb and services: it calls
    # checkApp() once for the selected app, which runs the cases instead.
    def checkApp(display, name, results, verbose=False):
        for case, expected in CASES:
            check(display, case, expected)
        if failures:
            results.fail("calcimport", "%d of %d imports wrong: %s"
                         % (len(failures), len(CASES), ", ".join(failures)))
    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "organizer"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
