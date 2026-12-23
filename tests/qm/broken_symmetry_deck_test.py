#!/usr/bin/env python3
"""qm_broken_symmetry_deck (#1198): the broken-symmetry box from the stored
setting to the deck, back by the importer, and past the input check.
No ecce-qm binary is needed.

    broken_symmetry_deck_test.py
"""
import os, re, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, os.pardir, os.pardir))
PARSERS = os.path.join(ROOT, "scripts", "parsers")
sys.path.insert(0, HERE)
import localise_deck_test

KEY = "ES.Theory.ECCEQM.BrokenSymmetry"
fails = 0


def check(ok, what):
    global fails
    print("  %s %s" % ("ok  " if ok else "FAIL", what))
    fails += not ok


def lines(deck, pat):
    return re.findall(pat, deck, re.M)


def main():
    print("deck")
    for rt in ("Energy", "Geometry", "Vibration"):
        d = localise_deck_test.deck(rt, None, [KEY + ": 1"])
        check(lines(d, r"^guess_mix.*$") == ["guess_mix true"] and lines(d, r"^method u\w+") != [],
              "%s, ticked: guess_mix true and an unrestricted method" % rt)
        for v in ("0", None):
            d = localise_deck_test.deck(rt, None, [KEY + ": " + v] if v else [])
            check(lines(d, r"^guess_mix.*$") == [] and lines(d, r"^method u") == [], "%s, setting %s: closed shell, no guess_mix" % (rt, v))
    # A stored tick outlives a change of the multiplicity: only a singlet uses it.
    d = localise_deck_test.deck("Energy", None, [KEY + ": 1", "ChemSys.Multiplicity: 3"])
    check(lines(d, r"^guess_mix.*$") == [], "triplet with a stored tick: no guess_mix")

    print("import")
    with tempfile.TemporaryDirectory(prefix="ecce-bsdeck-") as work:
        for name, note, want in (("bs", "kept; 0.010000 Eh (26.3 kJ/mol) below the closed-shell solution (-1.0 Eh)", ["1"]),
                                 ("closed", "none found lower; the closed-shell solution was kept", ["1"]),
                                 ("off", "not", [])):
            with open(os.path.join(work, name + ".qmout"), "w") as f:
                f.write("method uhf\ncharge 0\nmultiplicity 1\nbegin atoms\n1 H 1 0.0 0.0 0.0\n2 H 1 0.0 0.0 1.0\nend atoms\n")
                if name != "off":
                    f.write("broken_symmetry " + note + "\n")
            p = subprocess.run([sys.executable, os.path.join(PARSERS, "ECCE-QM.expt"), name + ".qmout"], cwd=work, capture_output=True)
            path = os.path.join(work, name + ".param")
            got = re.findall(r"^%s:\s*(\S+)" % re.escape(KEY), open(path).read(), re.M) if os.path.exists(path) else None
            check(p.returncode == 0 and got == want, "%s output: setting %s" % (name, got))

        print("input check")
        for mult, method, bad in ((1, "uhf", False), (1, "hf", True), (3, "uhf", True)):
            deck = os.path.join(work, "v.qmin")
            open(deck, "w").write("charge 0\nmultiplicity %d\nmethod %s\nbasis 6-31G*\nguess_mix true\ngeometry\nH 0 0 0\nH 0 0 1\nend\n" % (mult, method))
            p = subprocess.run([sys.executable, os.path.join(PARSERS, "verifyinput"), "-f", deck, "-c", "ECCE-QM"],
                               env=dict(os.environ, ECCE_HOME=ROOT), capture_output=True, text=True)
            warned = "guess_mix" in p.stdout and "does nothing" in p.stdout
            check(p.stdout.strip() != "" and warned == bad,
                  "mult %d, %s: %s" % (mult, method, "warned" if warned else "accepted"))
    print("%d failures" % fails)
    return 1 if fails else 0


sys.exit(main())
