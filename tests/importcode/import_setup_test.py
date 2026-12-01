#!/usr/bin/env python3
"""
An imported ORCA calculation keeps the settings its input carried, so a series
made from it writes them again (#1374).

    import_setup_test.py <importmeta-binary> <ecce-series-binary>

Each shipped example is imported in a local-mode data folder (no services,
isolated home), then ecce-series makes a calculation from it as the template.
The new deck must carry dispersion and the tight thresholds, an OptTS search
with its Hessian for the transition state, and none of the template's note.
"""

import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
EX = os.path.join(ROOT, "data", "client", "examples", "organic", "reactions")

# example -> (output, tokens of the "!" line, text that must be in the deck)
CASES = [
    ("orca-butadiene", "butadiene.out",
     ["D3BJ", "TightSCF", "TightOpt", "Freq"], []),
    ("orca-diels_alder_ts", "diels_alder_ts.out",
     ["D3BJ", "TightSCF", "OptTS", "Freq", "DEFGRID3"], ["Calc_Hess true"]),
]
NOTE = "template note"
fails = 0


def check(ok, what, got=""):
    global fails
    print("  %s %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        print("       got: %s" % got)
        fails += 1


def run_case(importmeta, series_bin, env, scratch, example, out, tokens, extra):
    print(example)
    proc = subprocess.run([importmeta, os.path.join(EX, example, out), "ORCA"],
                          env=env, capture_output=True, text=True, timeout=240)
    url = re.search(r"^url: (\S+)$", proc.stdout, re.M)
    if not check(proc.returncode == 0 and url, "imported", proc.stdout + proc.stderr):
        return
    tpl = url.group(1)
    tpl = tpl[len("file://"):] if tpl.startswith("file://") else tpl
    gui = dict(re.findall(r"^gui: ([^=]+)=(.*)$", proc.stdout, re.M))
    check(gui.get("ES.Theory.SCF.Dispersion") == "D3BJ", "stored dispersion", gui)
    check(gui.get("ES.Theory.SCF.ConvergenceTolerance") == "Tight", "stored SCF threshold", gui)

    folder = os.path.join(os.path.dirname(tpl), "series-" + example)
    os.makedirs(folder)
    meta = os.path.join(os.path.dirname(tpl), ".ecce-meta")
    if os.path.exists(meta):
        shutil.copy(meta, folder)
    r = subprocess.run([series_bin, tpl, folder, tpl], env=env,
                       capture_output=True, text=True, timeout=240)
    check(r.returncode == 0, "ecce-series exits 0", r.stdout + r.stderr)
    made = [d for d in os.listdir(folder) if os.path.isdir(os.path.join(folder, d))]
    if not check(len(made) == 1, "one calculation made", made):
        return
    calc = os.path.join(folder, made[0])
    decks = [f for f in os.listdir(os.path.join(calc, "Inputs"))
             if not f.startswith(".") and f.endswith((".orcain", ".inp"))]
    if not check(len(decks) == 1, "one ORCA deck", decks):
        return
    deck = open(os.path.join(calc, "Inputs", decks[0]), errors="replace").read()
    route = [ln for ln in deck.splitlines() if ln.startswith("!")][0].upper().split()
    for t in tokens:
        check(t.upper() in route, "route has " + t, route)
    check("OPT" not in route or "OPTTS" not in tokens, "no plain Opt next to OptTS", route)
    for t in extra:
        check(t in deck, "deck has " + t, deck)

    def holds_note(root):
        for top, _d, files in os.walk(root):
            for f in files:
                try:
                    if NOTE in open(os.path.join(top, f), errors="replace").read():
                        return True
                except OSError:
                    pass
        return False
    check(holds_note(tpl), "the template carries its note (control)")
    check(not holds_note(calc), "the new calculation does not carry it")


def main():
    importmeta, series_bin = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
    scratch = tempfile.mkdtemp(prefix="importsetup-")
    try:
        env = dict(os.environ)
        env["ECCE_HOME"] = ROOT
        env["ECCE_LOCAL_DATA"] = os.path.join(scratch, "data")
        env["ECCE_REALUSERHOME"] = env["HOME"] = os.path.join(scratch, "home")
        env.setdefault("ECCE_REALUSER", "importsetup")
        env["IMPORTMETA_ANNOTATE"] = "1"
        os.makedirs(env["HOME"])
        for example, out, tokens, extra in CASES:
            run_case(importmeta, series_bin, env, scratch, example, out, tokens, extra)
    finally:
        shutil.rmtree(scratch, ignore_errors=True)
    print("FAILED" if fails else "all passed")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
