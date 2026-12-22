#!/usr/bin/env python3
"""qm_df_deck (#1472): the density fitting option from the stored setting to the
deck, through every deck of a counterpoise job, and back by the importer.

    df_deck_test.py ECCE_QM_EXE

* ai.ecceqm writes "density_fitting true" when it is ticked and nothing
  otherwise, so that older calculations keep their input.
* The complex and all fragments of a counterpoise job carry it, and ecce-qm
  fits the ghost centres with the same functions as the real ones.
* ECCE-QM.expt sets the option from a fitted output and leaves it out for an
  exact one; verifyinput names a basis that has no fitting set.
"""
import os, re, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, os.pardir, os.pardir))
PARSERS = os.path.join(ROOT, "scripts", "parsers")
sys.path[:0] = [HERE, os.path.join(ROOT, "tests", "launch")]
import localise_deck_test
import counterpoise_test as cp

KEY = "ES.Theory.ECCEQM.DensityFitting"
fails = 0


def check(ok, what):
    global fails
    print("  %s %s" % ("ok  " if ok else "FAIL", what))
    fails += not ok


def fitLines(deck):
    return re.findall(r"^density_fitting.*$", deck, re.M)


def main():
    exe = os.path.abspath(sys.argv[1])
    env = dict(os.environ, ECCE_HOME=ROOT, ECCE_BASIS_DIR=os.path.join(ROOT, "data", "admin", "basissets"), OMP_NUM_THREADS="2")
    print("deck")
    for rt in ("Energy", "Geometry", "Vibration", "Transition State (Opt-TS)", "IRC"):
        for v, want in (("1", ["density_fitting true"]), ("0", []), (None, [])):
            got = fitLines(localise_deck_test.deck(rt, None, ["%s: %s" % (KEY, v)] if v else []))
            check(got == want, "%s, setting %s: %s" % (rt, v, got))
    with tempfile.TemporaryDirectory(prefix="ecce-dfdeck-") as work:
        print("counterpoise")
        cp.writeFiles(work, "cp", "ecceqm")
        with open(os.path.join(work, "cp.param"), "a") as out:
            out.write(KEY + ": 1\n")
        parts = cp.splitDeck(cp.generate(work, "cp", "ecceqm") or "")
        check(len(parts) == 5 and all(fitLines(d) == ["density_fitting true"] for d in parts.values()),
              "5 decks, each with the option: %s" % {k: len(fitLines(d)) for k, d in parts.items()})
        sizes = {}
        for name, deck in sorted(parts.items()):
            open(os.path.join(work, name + ".qmin"), "w").write(deck)
            p = subprocess.run([exe, name + ".qmin"], cwd=work, env=env, capture_output=True, text=True)
            m = re.search(r"^density_fitting (\S+)  # (\d+) functions", p.stdout, re.M)
            sizes[name] = m and (m[1], int(m[2]))
            open(os.path.join(work, name + ".qmout"), "w").write(p.stdout)
        whole = sizes.get("complex")
        check(whole is not None and whole[1] % 2 == 0 and
              all(sizes[f] == whole and sizes[f + "-own"] == (whole[0], whole[1] // 2) for f in ("fragment-1", "fragment-2")),
              "one fitting set; ghosts bring their functions: %s" % sizes)
        print("import")
        exact = re.sub(r"^density_fitting.*\n", "", parts["complex"], flags=re.M)
        open(os.path.join(work, "exact.qmin"), "w").write(exact)
        open(os.path.join(work, "exact.qmout"), "w").write(
            subprocess.run([exe, "exact.qmin"], cwd=work, env=env, capture_output=True, text=True).stdout)
        for name, want in (("complex", ["1"]), ("exact", [])):
            os.path.exists(os.path.join(work, name + ".param")) and os.unlink(os.path.join(work, name + ".param"))
            p = subprocess.run([sys.executable, os.path.join(PARSERS, "ECCE-QM.expt"), name + ".qmout"], cwd=work, env=env, capture_output=True)
            path = os.path.join(work, name + ".param")
            got = re.findall(r"^%s:\s*(\S+)" % re.escape(KEY), open(path).read(), re.M) if os.path.exists(path) else None
            check(p.returncode == 0 and got == want, "%s output: setting %s" % (name, got))
        print("input check")
        for basis, bad in (("6-31G*", False), ("def2-SVPD", True)):
            deck = os.path.join(work, "v.qmin")
            open(deck, "w").write("method b3lyp\nbasis %s\ndensity_fitting true\ngeometry\nHe 0 0 0\nend\n" % basis)
            p = subprocess.run([sys.executable, os.path.join(PARSERS, "verifyinput"), "-f", deck, "-c", "ECCE-QM"], env=env, capture_output=True, text=True)
            named = "no fitting set for the basis \"%s\"" % basis in p.stdout
            check(p.stdout.strip() != "" and named == bad and "density_fitting\" is not" not in p.stdout, "%s: %s" % (basis, "refused by name" if named else "accepted"))
    print("%d failures" % fails)
    return 1 if fails else 0


sys.exit(main())
