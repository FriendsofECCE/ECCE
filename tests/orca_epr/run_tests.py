#!/usr/bin/env python3
"""ORCA relativistic Hamiltonian and EPR properties (#820): decks from the real ai.orca."""
import os, shutil, subprocess, sys, tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), os.pardir, os.pardir))
PARSERS = os.path.join(ROOT, "scripts", "parsers")
NO2 = ("# frag\nnum_atoms: 3\ntitle: no2\natom_info: symbol\natom_list:\n"
       "N 0.0 0.0 0.0\nO 0.0 1.1 0.6\nO 0.0 -1.1 0.6\n")
fails = 0


def check(ok, what):
    global fails
    print("  %s %s" % ("ok  " if ok else "FAIL", what))
    fails += not ok


def deck(work, extra, basis="useRouteCard def2-SVP\n", warn=None):
    shutil.copy(os.path.join(PARSERS, "orca.tpl"), os.path.join(work, "t.tpl"))
    open(os.path.join(work, "w.frag"), "w").write(NO2)
    open(os.path.join(work, "w.basis"), "w").write(basis)
    open(os.path.join(work, "w.param"), "w").write(
        "Category: DFT\nTheory: UDFT\nRunType: Energy\nCharge: 0\n"
        "ChemSys.Multiplicity: 2\nES.Theory.DFT.XCFunctionals: B3LYP\n" + extra)
    p = subprocess.run(["python3", os.path.join(PARSERS, "ai.orca"), "-p", "-f",
                        "-b", "-c", "-n", "w", "-t", "t.tpl"], cwd=work,
                       env=dict(os.environ, ECCE_HOME=ROOT),
                       capture_output=True, text=True)
    if p.returncode:
        raise RuntimeError(p.stderr)
    if warn is not None:
        warn.append(p.stderr)
    return open(os.path.join(work, "t.tpl")).read()


def main():
    with tempfile.TemporaryDirectory() as work:
        d = deck(work, "")
        check("%eprnmr" not in d,
              "nothing set: no %eprnmr")
        route = lambda t: [l for l in t.splitlines() if l.startswith("!")][0].split()
        check(not set(route(d)) & {"ZORA", "DKH2", "X2C"}, "nothing set: no relativistic keyword")
        for rel in ("ZORA", "DKH2", "X2C"):
            r = route(deck(work, "ES.Theory.SCF.Relativistic: %s\n" % rel))
            check(r.count(rel) == 1, rel + " once on the route line")
        r = route(deck(work, "ES.Theory.SCF.Relativistic: None\n"))
        check(not set(r) & {"ZORA", "DKH2", "X2C"}, "None writes nothing")
        d = deck(work, "ES.Theory.EPR.Use: 0\nES.Theory.EPR.GTensor: 1\n")
        check("%eprnmr" not in d, "EPR off: no block even with options stored")
        d = deck(work, "ES.Theory.EPR.Use: 1\nES.Theory.EPR.GTensor: 1\nES.Theory.EPR.Hyperfine: 1\nES.Theory.EPR.Elements: N, O\n")
        check("%eprnmr\n  gtensor true\n  Nuclei = all N { aiso, adip, aorb }\n  Nuclei = all O { aiso, adip, aorb }\nend\n" in d,
              "g tensor + hyperfine for N and O")
        check(d.index("%eprnmr") > d.index("\n*\n"), "the block follows the coordinates (ORCA refuses it before them)")
        d = deck(work, "ES.Theory.EPR.Use: 1\nES.Theory.EPR.GTensor: 1\nES.Theory.EPR.Hyperfine: 1\nES.Theory.EPR.Elements:\n")
        check("Nuclei = all N { aiso, adip, aorb }\n  Nuclei = all O { aiso, adip, aorb }\n" in d and "all {" not in d,
              "no elements: each element there is, by name (ORCA gives zeros for a bare 'all')")
        d = deck(work, "ES.Theory.EPR.Use: 1\nES.Theory.EPR.GTensor: 0\nES.Theory.EPR.Hyperfine: 1\nES.Theory.EPR.Elements: n\n")
        check("gtensor" not in d and "all N {" in d, "hyperfine only; symbol capitalised")
        d = deck(work, "ES.Theory.EPR.Use: 1\nES.Theory.EPR.GTensor: 1\nES.Theory.EPR.Hyperfine: 0\n")
        check("gtensor true" in d and "Nuclei" not in d, "g tensor only")
        # Basis sets and the Hamiltonian (names only; ORCA's acceptance is checked by hand).
        def warned(rel, basis, extra=""):
            w = []
            deck(work, ("ES.Theory.SCF.Relativistic: %s\n" % rel) + extra, basis, w)
            return "[Relativistic]" in w[0]
        check(not warned("X2C", "useRouteCard x2c-TZVPall\n"), "X2C with x2c-TZVPall: no warning")
        check(warned("ZORA", "useRouteCard def2-SVP\n"), "ZORA with def2-SVP: warning")
        check(warned("ZORA", "useRouteCard x2c-SVPall\n"), "ZORA with an x2c set: warning")
        check(warned("None", "useRouteCard x2c-SVPall\n"), "no Hamiltonian with an x2c set: warning")
        check(not warned("None", "useRouteCard def2-SVP\n"), "no Hamiltonian with def2-SVP: no warning")
        check(not warned("DKH2", "useRouteCard cc-pVDZ-DK\n"), "DKH2 with a -DK set: no warning")
        mixed = '%basis\nNewGTO N "SARC-ZORA-TZVP" end\nNewGTO O "def2-SVP" end\nend\n'
        check(not warned("ZORA", mixed), "ZORA, SARC heavy atom beside a generic set: no warning")
        check(warned("DKH2", mixed), "DKH2 with a SARC-ZORA set: warning")
        w = []
        deck(work, "ES.Theory.SCF.Relativistic: ZORA\n", "useRouteCard def2-SVP\n", w)
        check("not made for the ZORA Hamiltonian" in w[0] and "\n" == w[0][-1] and w[0].count("\n") == 1,
              "one plain sentence, one line")
        for rel, aux in (("X2C", "x2c/J"), ("ZORA", "SARC/J"), ("DKH2", "SARC/J"), ("None", "def2/J")):
            r = route(deck(work, "ES.Theory.SCF.Relativistic: %s\nES.Theory.SCF.RIMode: RIJONX\n" % rel))
            check(aux in r, "%s with RI: auxiliary set %s" % (rel, aux))
        r = route(deck(work, "ES.Theory.SCF.Relativistic: X2C\n"))
        check(not [t for t in r if t.endswith("/J")], "no RI chosen: no auxiliary set written")
        # SARC exponents of 1e7 and more must not fuse with the index number.
        sys.path.insert(0, PARSERS)
        import io, contextlib
        from wrORCAGBS import writeORCAShell
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            writeORCAShell("S", [["146719469.982855", "0.028"], ["21236122.71948", "-0.0076"], ["5.5", "1.0"]], 0)
        rows = [l.split() for l in buf.getvalue().splitlines()[1:]]
        check([len(r) for r in rows] == [3, 3, 3] and rows[1][1] == "21236122.71948000",
              "explicit block: index, exponent and coefficient stay three fields")
    print("FAILED: %d" % fails if fails else "all passed")
    return 1 if fails else 0


sys.exit(main())
