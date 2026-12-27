#!/usr/bin/env python3
"""ORCA optimisation in Cartesian coordinates (COPT): decks from the real ai.orca and the checker's note."""
import os, subprocess, sys, tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), os.pardir, os.pardir))
PARSERS = os.path.join(ROOT, "scripts", "parsers")
FRAG = "# frag\nnum_atoms: 3\ntitle: hcn\natom_info: symbol\natom_list:\nC 0.0 0.0 0.0\nN 0.0 0.0 1.16\nH 0.0 0.05 -1.07\n"
FROZEN = '<GeomConstraintModel>\n<Constraint type="fixed">\n<Group>0</Group>\n</Constraint>\n</GeomConstraintModel>\n'
BOND = '<GeomConstraintModel>\n<Constraint type="bond">\n<Value>1.16</Value>\n<Group>0 1</Group>\n</Constraint>\n</GeomConstraintModel>\n'
fails = 0


def check(ok, what):
    global fails
    print("  %s %s" % ("ok  " if ok else "FAIL", what))
    fails += not ok


def deck(work, runtype, extra, con=None):
    open(os.path.join(work, "t.tpl"), "wb").write(open(os.path.join(PARSERS, "orca.tpl"), "rb").read())
    open(os.path.join(work, "w.frag"), "w").write(FRAG)
    open(os.path.join(work, "w.basis"), "w").write("useRouteCard def2-SVP\n")
    open(os.path.join(work, "w.param"), "w").write(
        "Category: DFT\nTheory: RDFT\nRunType: %s\nCharge: 0\nChemSys.Multiplicity: 1\n"
        "ES.Theory.DFT.XCFunctionals: B3LYP\n%s" % (runtype, extra))
    args = ["-p", "-f", "-b", "-n", "w", "-t", "t.tpl"]
    if con:
        open(os.path.join(work, "w.con"), "w").write(con)
        args.insert(3, "-c")
    p = subprocess.run([sys.executable, os.path.join(PARSERS, "ai.orca")] + args, cwd=work,
                       env=dict(os.environ, ECCE_HOME=ROOT), capture_output=True, text=True)
    if p.returncode:
        raise RuntimeError(p.stderr)
    return open(os.path.join(work, "t.tpl")).read(), p.stderr


def bang(text):
    return [l for l in text.splitlines() if l.startswith("!")][0].split()


def main():
    cart = "ES.Runtype.GeomOpt.Coordinates: Cartesian\n"
    with tempfile.TemporaryDirectory() as work:
        old, _ = deck(work, "Geometry", "")
        internal, _ = deck(work, "Geometry", "ES.Runtype.GeomOpt.Coordinates: Internal\n")
        check(old == internal and "Opt" in bang(old), "absent key and Internal give the same deck, with Opt")
        text, _ = deck(work, "Geometry", cart)
        check("COpt" in bang(text) and "Opt" not in bang(text), "Cartesian writes COpt: " + " ".join(bang(text)))
        check(text.replace("COpt", "Opt") == old, "COpt is the only change")
        text, _ = deck(work, "GeoVib", cart)
        check(bang(text)[-2:] == ["COpt", "Freq"] or ("COpt" in bang(text) and "Freq" in bang(text)), "GeoVib: COpt Freq")
        text, _ = deck(work, "Geometry", cart + "ES.Runtype.GeomOpt.SearchFor: Transition State\n"
                       "ES.Runtype.GeomOpt.InitialHessian: Calculate\n")
        check("OptTS" in bang(text) and "COpt" not in bang(text), "a TS search keeps OptTS")
        text, err = deck(work, "Geometry", cart, FROZEN)
        check("COpt" in bang(text) and "{ C 0 C }" in text and "[COpt]" not in err, "frozen atoms keep COpt")
        text, err = deck(work, "Geometry", cart, BOND)
        check("Opt" in bang(text) and "COpt" not in bang(text) and "[COpt]" in err,
              "a bond constraint falls back to Opt with a warning")
        # The checker: a note for Opt near 180 degrees, none once COpt is chosen.
        for keyword, want in (("Opt", True), ("COpt", False)):
            text, _ = deck(work, "Geometry", cart if keyword == "COpt" else "")
            open(os.path.join(work, "c.inp"), "w").write(text)
            p = subprocess.run([sys.executable, os.path.join(PARSERS, "verifyinput"), "-f", "c.inp", "-c", "ORCA", "-a", "3"],
                               cwd=work, env=dict(os.environ, ECCE_HOME=ROOT), capture_output=True, text=True)
            notes = [l for l in p.stdout.splitlines() if "|coordinates|" in l]
            check(bool(notes) == want and "BAD|" not in p.stdout and "|keywords|" not in p.stdout,
                  "checker with %s: %s" % (keyword, "a note" if want else "no note"))
    print("FAILED: %d" % fails if fails else "all passed")
    return 1 if fails else 0


sys.exit(main())
