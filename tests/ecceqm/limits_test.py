#!/usr/bin/env python3
"""ECCE-QM's SCF iteration and geometry step limits (#504).

ai.ecceqm writes `maxiter` and `maxsteps` from the Theory and Runtype Details
only when they differ from the engine's own (150 and 100), `maxsteps` only for
run types that move the atoms; ECCE-QM.expt reads them back from the deck.
"""
import os
import re
import subprocess
import sys
import tempfile

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(REPO, "tests", "launch"))
import counterpoise_test as cp  # noqa: E402

SCF, STEPS = "ES.Theory.ECCEQM.MaxIterations", "ES.Runtype.ECCEQM.MaxSteps"
CASES = [("Geometry", {}, {}),
         ("Geometry", {SCF: 150, STEPS: 100}, {}),
         ("Geometry", {SCF: 400, STEPS: 250}, {"maxiter": "400", "maxsteps": "250"}),
         ("GeoVib", {STEPS: 40}, {"maxsteps": "40"}),
         ("Transition State (Opt-TS)", {STEPS: 300}, {"maxsteps": "300"}),
         ("Energy", {SCF: 60, STEPS: 250}, {"maxiter": "60"}),
         ("IRC", {SCF: 300, STEPS: 250}, {"maxiter": "300"})]
OUTPUT = """# ecce-qm output, format version 1
method b3lyp
runtype %s
charge 0
multiplicity 1
basis def2-svp
begin atoms
1 O 8 0.0 0.0 0.0
end atoms
"""
failures = []


def check(ok, what):
    print("%s  %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        failures.append(what)


def limits(text):
    return dict(re.findall(r"^(maxiter|maxsteps) (\S+)$", text, re.M))


with tempfile.TemporaryDirectory(prefix="ecceqm-limits-") as work:
    for i, (runtype, settings, want) in enumerate(CASES):
        name = "c%d" % i
        cp.writeFiles(work, name, "ecceqm", counterpoise=False)
        path = os.path.join(work, name + ".param")
        param = open(path).read().replace("RunType: Energy", "RunType: " + runtype)
        with open(path, "w") as out:
            out.write(param + "".join("%s: %s\n" % item for item in settings.items()))
        deck = cp.generate(work, name, "ecceqm")
        check(deck is not None and limits(deck) == want, "%s %s writes %s" % (runtype, settings, want))
        if not deck:
            continue
        root = os.path.join(work, "i%d" % i)
        engine = re.search(r"^runtype (\S+)", deck, re.M)[1]
        open(root + ".qmin", "w").write(deck)
        open(root + ".qmout", "w").write(OUTPUT % engine)
        subprocess.run([sys.executable, os.path.join(REPO, "scripts", "parsers", "ECCE-QM.expt"),
                        root + ".qmout"], check=True, env=dict(os.environ, ECCE_HOME=REPO))
        back = open(root + ".param").read()
        got = {k: re.search(re.escape(key) + r":\s*(\S+)", back) for k, key in
               (("maxiter", SCF), ("maxsteps", STEPS))}
        check({k: m[1] for k, m in got.items() if m} == want, "%s: the import gives them back" % runtype)
print("%d failure(s)" % len(failures))
sys.exit(1 if failures else 0)
