#!/usr/bin/env python3
"""qm_mp2_deck (#1570): MP2 from the stored setting to the deck, back by the
importer from an output, and past the input check.  No ecce-qm binary is needed.
"""
import os, re, shutil, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, os.pardir, os.pardir))
PARSERS = os.path.join(ROOT, "scripts", "parsers")
fails = 0


def check(ok, what):
    global fails
    print("  %s %s" % ("ok  " if ok else "FAIL", what))
    fails += not ok


def deck(extra=(), mult="1", runtype="Energy"):
    """The deck, or the error text when ai.ecceqm refuses the settings."""
    work = tempfile.mkdtemp(prefix="ecce-mp2deck-")
    try:
        shutil.copy(os.path.join(PARSERS, "ecceqm.tpl"), os.path.join(work, "t.tpl"))
        open(os.path.join(work, "w.frag"), "w").write(
            "# frag\nnum_atoms: 3\ntitle: w\natom_info: symbol\natom_list:\n"
            "O 0 0 0.1\nH 0 0.76 -0.47\nH 0 -0.76 -0.47\n")
        open(os.path.join(work, "w.basis"), "w").write("basis cc-pVDZ\nend\n")
        params = ["Category: MP2", "Theory: MP2", "RunType: " + runtype, "Charge: 0",
                  "ChemSys.Multiplicity: " + mult]
        open(os.path.join(work, "w.param"), "w").write("\n".join(params + list(extra)) + "\n")
        p = subprocess.run([sys.executable, os.path.join(PARSERS, "ai.ecceqm"), "-p", "-f", "-b",
                            "-n", "w", "-t", "t.tpl"], cwd=work, capture_output=True,
                           text=True, env=dict(os.environ, ECCE_HOME=ROOT))
        if p.returncode:
            return None, p.stdout + p.stderr
        return open(os.path.join(work, "t.tpl")).read(), ""
    finally:
        shutil.rmtree(work, ignore_errors=True)


def verify(work, text):
    d = os.path.join(work, "v.qmin")
    open(d, "w").write(text)
    p = subprocess.run([sys.executable, os.path.join(PARSERS, "verifyinput"), "-f", d, "-c", "ECCE-QM"],
                       env=dict(os.environ, ECCE_HOME=ROOT), capture_output=True, text=True)
    return p.stdout


def main():
    print("deck")
    d, _ = deck()
    check(re.findall(r"^method (\S+)$", d, re.M) == ["mp2"], "closed shell -> method mp2")
    check("frozen_core" not in d and "mp2_density_fitting" not in d, "defaults write nothing")
    d, _ = deck(mult="2")
    check(re.findall(r"^method (\S+)$", d, re.M) == ["ump2"], "multiplicity 2 -> ump2")
    d, _ = deck(["ES.Theory.ECCEQM.MP2AllElectrons: 1", "ES.Theory.ECCEQM.MP2Fitting: 0"])
    check("frozen_core false" in d, "all electrons -> frozen_core false")
    check("mp2_density_fitting false" in d, "no fitting -> mp2_density_fitting false")
    d, _ = deck(["ES.Theory.ECCEQM.Dispersion: 1", "ES.Theory.ECCEQM.Solvent: Water",
                 "ES.Theory.ECCEQM.Virtuals: Improved (IVO)", "ES.Theory.TDDFT.Use: 1",
                 "ES.Theory.TDDFT.NStates: 5"])
    has = [w for w in ("dispersion", "solvent", "virtuals", "excited_states") if w in d]
    check(not has, "stale D3/solvent/IVO/excited ticks dropped: %s" % has)
    d, err = deck(runtype="Geometry")
    check(d is None and "single-point" in err, "Optimize refused: %s" % err.strip()[:60])

    print("import")
    with tempfile.TemporaryDirectory(prefix="ecce-mp2deck-") as work:
        def imp(method, lines):
            f = os.path.join(work, "a.qmout")
            open(f, "w").write("method %s\ncharge 0\nmultiplicity 1\n%sbegin atoms\n1 H 1 0.0 0.0 0.0\n"
                               "2 H 1 0.0 0.0 1.0\nend atoms\n" % (method, lines))
            p = subprocess.run([sys.executable, os.path.join(PARSERS, "ECCE-QM.expt"), "a.qmout"],
                               cwd=work, capture_output=True)
            return p.returncode, open(os.path.join(work, "a.param")).read()
        for method in ("mp2", "ump2", "rmp2"):
            rc, par = imp(method, "mp2 rmp2\nmp2_frozen_core true 1\nmp2_density_fitting auto\n")
            check(rc == 0 and re.search(r"^Category:\s*MP2$", par, re.M) and re.search(r"^Theory:\s*MP2$", par, re.M)
                  and "MP2AllElectrons" not in par and "MP2Fitting" not in par,
                  "%s -> MP2, defaults left alone" % method)
        rc, par = imp("mp2", "mp2_frozen_core false 0\nmp2_density_fitting false\n")
        check("ES.Theory.ECCEQM.MP2AllElectrons:\t1" in par, "frozen core false -> MP2AllElectrons 1")
        check("ES.Theory.ECCEQM.MP2Fitting:\t0" in par, "fitting false -> MP2Fitting 0")
        rc, par = imp("mp2", "mp2_frozen_core true 1\nmp2_density_fitting true\n")
        check("MP2Fitting" not in par, "fitting true -> default")

        print("input check")
        base = "charge %s\nmultiplicity %s\nmethod %s\nbasis cc-pVDZ\n%sgeometry\nO 0 0 0.1\nH 0 0.76 -0.47\nH 0 -0.76 -0.47\nend\n"
        out = verify(work, base % (0, 1, "mp2", "frozen_core true\nmp2_density_fitting auto\n"))
        check(out.strip() and "BAD" not in out and "is not a method" not in out, "good mp2 deck accepted")
        out = verify(work, base % (1, 2, "ump2", ""))
        check("BAD" not in out, "ump2 with multiplicity 2 accepted")
        for what, extra in (("runtype optimize", "runtype optimize\n"), ("solvent", "solvent water\n"),
                            ("d3bj", "dispersion d3bj\n"), ("ivo", "virtuals ivo\n"),
                            ("excited_states", "excited_states 3\n"), ("polarizability", "polarizability true\n")):
            out = verify(work, base % (0, 1, "mp2", extra))
            check("MP2 does not take" in out, "mp2 with %s flagged" % what)
        out = verify(work, base % (1, 2, "romp2", ""))
        check("romp2" in out and "BAD" in out, "romp2 with multiplicity 2 flagged")
        out = verify(work, base % (0, 1, "mp2", "frozen_core maybe\nmp2_density_fitting yes\n"))
        check(out.count("BAD|") >= 2 or out.count("takes") >= 2, "bad frozen_core / mp2_density_fitting values flagged")
    print("%d failures" % fails)
    return 1 if fails else 0


sys.exit(main())
