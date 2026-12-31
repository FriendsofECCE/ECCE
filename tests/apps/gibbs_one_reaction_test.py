#!/usr/bin/env python3
"""
One Gibbs energy of reaction in every window (#1512), on stored calculations.

butadiene + ethylene -> cyclohexene from the stored ORCA examples
(organic/reactions).  ORCA's own G uses Grimme's quasi-RRHO entropy with
w0 = 100 cm-1, which is ECCE's default treatment, and the rotational symmetry
number of the point group it found (printed in the output).  So the delta G
the Energy Calculator and the Reaction overview show for that treatment must
equal the sum of the stored EGIBBS values, computed by hand here.  The
symmetry number has to reach ecce-thermo from the stored calculation:
without it every molecule is treated as sigma = 1 and delta G is off by
RT ln(sigma products).

Checked:
- every stored ORCA example that printed a symmetry number stores it
  (Props/THERMOSIGMA), as a calculation parsed today does;
- per molecule, ecce-thermo's G at qrrho-grimme:100 equals ORCA's EGIBBS;
- the Energy Calculator (comparedialog) and the Reaction overview
  (reactionoverview) give the same delta G, and it equals the hand value.

Same installed tree and isolation as run_tests.py.  Exit 77 (skip) without
an install or Xvfb.
"""

import glob
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps       # noqa: E402
import run_tests  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(HERE))
EX = os.path.join(ROOT, "data", "client", "examples")
PROJECT_META = os.path.join(ROOT, "tools", "screenshots", "data", "project.ecce-meta")
KJ = 2625.4996394799
TREATMENT = "qrrho-grimme:100"
# name, stored calculation, coefficient (products positive)
SPECIES = [("butadiene", "organic/reactions/orca-butadiene/stored/butadiene", -1),
           ("ethylene", "organic/reactions/orca-ethylene/stored/ethylene", -1),
           ("cyclohexene", "organic/reactions/orca-cyclohexene/stored/cyclohexene", 1)]

failures = []


def check(ok, what, detail=""):
    print("%s %s%s" % ("ok   " if ok else "FAIL ", what,
                       ("\n      " + detail) if (detail and not ok) else ""))
    if not ok:
        failures.append(what)
    return ok


def stored(calc, key):
    path = os.path.join(calc, "Props", key)
    if not os.path.exists(path):
        return None
    m = re.search(r">\s*(-?\d+(?:\.\d+)?)\s*<", open(path).read())
    return float(m.group(1)) if m else None


def orcaOutput(calc):
    text = ""
    for f in sorted(glob.glob(os.path.join(calc, "Outputs", "*.out"))):
        text += open(f, errors="replace").read()
    return text


def printedSigma(text):
    found = re.findall(r"Point Group:\s*([^\s,]+)\s*,\s*Symmetry Number:\s*(\d+)", text)
    return (found[-1][0], int(found[-1][1])) if found else (None, None)


def storedSigmas():
    """Every stored ORCA example that printed a symmetry number keeps it."""
    missing = []
    seen = 0
    for meta in glob.glob(os.path.join(EX, "**", "stored", "*", ".ecce-meta"), recursive=True):
        calc = os.path.dirname(meta)
        if "\tORCA" not in open(meta, errors="replace").read():
            continue
        group, sigma = printedSigma(orcaOutput(calc))
        if sigma is None:
            continue
        seen += 1
        if stored(calc, "THERMOSIGMA") != sigma:
            missing.append("%s (%s, sigma %d)" % (os.path.relpath(calc, EX), group, sigma))
    check(seen > 10 and not missing,
          "every stored ORCA example keeps the symmetry number ORCA printed (%d seen)" % seen,
          "%d without it, e.g. %s" % (len(missing), "; ".join(missing[:6])))


def handDeltaG():
    """The reaction's delta G from the stored EGIBBS values, in kJ/mol."""
    print("hand computation from the stored numbers (Hartree):")
    total = 0.0
    for name, rel, coeff in SPECIES:
        calc = os.path.join(EX, rel)
        g, te = stored(calc, "EGIBBS"), stored(calc, "TE")
        text = orcaOutput(calc)
        group, sigma = printedSigma(text)
        print("    %+d * %-12s EGIBBS %.8f  TE %.8f  ORCA: %s, sigma %s" % (coeff, name, g, te, group, sigma))
        check("QRRHO of S. Grimme" in text and "reference frequency of 100.0 cm-1" in text and
              re.search(r"Temperature\s+\.\.\.\s+298\.15 K", text) is not None,
              "%s: ORCA's G is Grimme's quasi-RRHO, w0 = 100 cm-1, at 298.15 K" % name)
        total += coeff * g
    print("    delta G = %.8f Hartree = %.3f kJ/mol" % (total, total * KJ))
    return total * KJ


def thermoCli(urls):
    """Per molecule: (sigma, G in Hartree) from `ecce-thermo --json`."""
    home = tempfile.mkdtemp(prefix="ecce-gibbs-home-")
    out = {}
    try:
        env = dict(os.environ, ECCE_HOME=apps.INSTALL, ECCE_REALUSERHOME=home)
        for name, url in urls.items():
            text = subprocess.run([os.path.join(apps.INSTALL, "bin", "ecce-thermo"), url,
                                   "--treatment", TREATMENT, "--json"],
                                  env=env, capture_output=True, text=True).stdout
            s = re.search(r'"symmetryNumber": (\d+)', text)
            g = re.search(r'"%s": \{"H": [^,]+, "S": [^,]+, "G": ([-0-9.eE+]+)' % re.escape(TREATMENT), text)
            out[name] = (int(s.group(1)) if s else None, float(g.group(1)) if g else None, text)
    finally:
        shutil.rmtree(home, ignore_errors=True)
    return out


def gRowDelta(answer):
    """B - A in kJ/mol of the last G row (the Copy text, full precision)."""
    # A table row has the two sums and the differences; notes about G have none.
    rows = [l for l in answer.split(" | ")
            if re.match(r"G( |\()", l) and len(re.findall(r"-?\d+\.\d+", l)) >= 3]
    vals = [float(x) for x in re.findall(r"-?\d+\.\d+", rows[-1])] if rows else []
    return (vals[2] if vals else None), (rows[-1] if rows else "")


def run(display):
    storedSigmas()
    want = handDeltaG()
    data = tempfile.mkdtemp(prefix="ecce-gibbs-data-")
    work = tempfile.mkdtemp(prefix="ecce-gibbs-")
    try:
        project = os.path.join(data, "users", "local", "gibbs-1512")
        os.makedirs(project)
        shutil.copy(PROJECT_META, os.path.join(project, ".ecce-meta"))
        urls = {}
        for name, rel, coeff in SPECIES:
            calc = os.path.join(project, name)
            shutil.copytree(os.path.join(EX, rel), calc, ignore=shutil.ignore_patterns(".DAV"))
            urls[name] = "file://" + calc
        cli = thermoCli(urls)
        for name, rel, coeff in SPECIES:
            sigma, g, text = cli[name]
            own = stored(os.path.join(EX, rel), "EGIBBS")
            printed = printedSigma(orcaOutput(os.path.join(EX, rel)))[1]
            check(sigma == printed, "%s: ecce-thermo uses ORCA's symmetry number %s" % (name, printed),
                  "it used %s" % sigma)
            check(g is not None and abs((g - own) * KJ) < 0.2,
                  "%s: ecce-thermo's G (%s) equals ORCA's EGIBBS" % (name, TREATMENT),
                  ("%.8f vs %.8f (%.2f kJ/mol)" % (g, own, (g - own) * KJ)) if g is not None
                  else text[-400:])
        sideA = "%s,%s" % (urls["butadiene"], urls["ethylene"])
        sideB = urls["cyclohexene"]
        rx = os.path.join(work, "reactions.txt")
        with open(rx, "w") as handle:
            handle.write("%s, %s -> %s\n" % (urls["butadiene"], urls["ethylene"], sideB))
        cmds = os.path.join(work, "commands")
        with open(cmds, "w") as handle:
            handle.write("\n".join([
                "gibbstreatment %s" % TREATMENT,
                "comparedialog %s %s -" % (sideA, sideB),
                "reactionoverview %s %s" % (rx, TREATMENT),
            ]) + "\n")
        result = apps.run(display, "organizer", windowTimeout=60, settle=300,
                          ready=apps.organizer_done(cmds),
                          env={"ECCE_TEST_ORGANIZER": cmds,
                               "ECCE_ORGANIZER_OPEN": urls["butadiene"],
                               "ECCE_LOCAL_DATA": data})
        log = result.log or ""
        if result.crashed:
            check(False, "the Organizer ran", "CRASHED (%s)" % result.signalName)
            return
        calc = re.findall(r"ECCE_TEST_ORGANIZER: comparedialog .*?: (ok.*)", log)
        over = re.findall(r"ECCE_TEST_ORGANIZER: reactionoverview .*?: (ok.*)", log)
        if not check(len(calc) == 1 and len(over) == 1, "both windows answered", run_tests._tail(log, 30)):
            return
        ec, row = gRowDelta(calc[0])
        m = re.search(r"(?:^| \| )reaction 1 (\S+) (\S+) (\S+) (\S+)(?: \||$)", over[0])
        ro = float(m.group(2)) if m else None
        print("delta G / kJ/mol: by hand %.3f, Energy Calculator %s, Reaction overview %s"
              % (want, ec, ro))
        own = [l for l in calc[0].split(" | ") if "program's own" in l]
        if own:
            print("    Energy Calculator: %s" % own[0])
        check(ec is not None, "Energy Calculator: a G row", calc[0][:600])
        check(ro is not None, "Reaction overview: reaction 1 has a delta G", over[0][:600])
        if ec is not None and ro is not None:
            check(abs(ec - ro) < 0.01, "the two windows give the same delta G",
                  "%.3f vs %.3f" % (ec, ro))
        if ec is not None:
            check(abs(ec - want) < 0.3, "Energy Calculator: delta G equals the hand value",
                  "%.3f vs %.3f (%s)" % (ec, want, row))
        if ro is not None:
            check(abs(ro - want) < 0.3, "Reaction overview: delta G equals the hand value",
                  "%.3f vs %.3f" % (ro, want))
    finally:
        shutil.rmtree(data, ignore_errors=True)
        shutil.rmtree(work, ignore_errors=True)


def main():
    def checkApp(display, name, results, verbose=False):
        run(display)
        if failures:
            results.fail("gibbs", "one reaction, two delta G: %s" % ", ".join(failures))
    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "organizer"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
