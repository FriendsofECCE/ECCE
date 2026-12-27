#!/usr/bin/env python3
"""qm_meta_gga_deck (#1570): r2SCAN, TPSS and TPSSh from the stored setting to
the deck, back by the importer, and past the input check.  The leading "r" of
r2scan must not be read as the restricted prefix.  No ecce-qm binary is needed.
"""
import os, re, shutil, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, os.pardir, os.pardir))
PARSERS = os.path.join(ROOT, "scripts", "parsers")
fails = 0
NAMES = (("r2SCAN", "r2scan"), ("TPSS", "tpss"), ("TPSSh", "tpssh"))


def check(ok, what):
    global fails
    print("  %s %s" % ("ok  " if ok else "FAIL", what))
    fails += not ok


def deck(functional, extra=(), mult="1"):
    work = tempfile.mkdtemp(prefix="ecce-metadeck-")
    try:
        shutil.copy(os.path.join(PARSERS, "ecceqm.tpl"), os.path.join(work, "t.tpl"))
        open(os.path.join(work, "w.frag"), "w").write(
            "# frag\nnum_atoms: 3\ntitle: w\natom_info: symbol\natom_list:\n"
            "O 0 0 0.1\nH 0 0.76 -0.47\nH 0 -0.76 -0.47\n")
        open(os.path.join(work, "w.basis"), "w").write("basis 6-31G*\nend\n")
        params = ["Category: DFT", "Theory: DFT", "RunType: Energy", "Charge: 0",
                  "ChemSys.Multiplicity: " + mult, "ES.Theory.DFT.XCFunctionals: " + functional]
        open(os.path.join(work, "w.param"), "w").write("\n".join(params + list(extra)) + "\n")
        p = subprocess.run([sys.executable, os.path.join(PARSERS, "ai.ecceqm"), "-p", "-f", "-b",
                            "-n", "w", "-t", "t.tpl"], cwd=work, capture_output=True,
                           text=True, env=dict(os.environ, ECCE_HOME=ROOT))
        if p.returncode:
            raise RuntimeError(p.stderr)
        return open(os.path.join(work, "t.tpl")).read()
    finally:
        shutil.rmtree(work, ignore_errors=True)


def main():
    print("deck")
    for name, kw in NAMES:
        d = deck(name)
        check(re.findall(r"^method (\S+)$", d, re.M) == [kw], "%s -> method %s" % (name, kw))
        d = deck(name, ["ES.Theory.ECCEQM.Unrestricted: 1"], "2")
        check(re.findall(r"^method (\S+)$", d, re.M) == ["u" + kw], "%s unrestricted -> u%s" % (name, kw))
        # Density fitting and D3(BJ) are kept; a stale excited-state tick is dropped.
        d = deck(name, ["ES.Theory.ECCEQM.DensityFitting: 1", "ES.Theory.ECCEQM.Dispersion: 1",
                        "ES.Theory.TDDFT.Use: 1", "ES.Theory.TDDFT.NStates: 5"])
        has = [w for w in ("density_fitting true", "dispersion d3bj", "excited_states") if w in d]
        check(has == ["density_fitting true", "dispersion d3bj"], "%s with ticks: %s" % (name, has))

    print("import")
    with tempfile.TemporaryDirectory(prefix="ecce-metadeck-") as work:
        for name, kw in NAMES:
            for prefix in ("", "u", "r", "ro"):
                f = os.path.join(work, "a.qmout")
                open(f, "w").write("method %s%s\ncharge 0\nmultiplicity 1\nbegin atoms\n1 H 1 0.0 0.0 0.0\n2 H 1 0.0 0.0 1.0\nend atoms\n" % (prefix, kw))
                p = subprocess.run([sys.executable, os.path.join(PARSERS, "ECCE-QM.expt"), "a.qmout"], cwd=work, capture_output=True)
                got = re.findall(r"^ES.Theory.DFT.XCFunctionals:\s*(\S+)", open(os.path.join(work, "a.param")).read(), re.M)
                check(p.returncode == 0 and got == [name], "%s%s read back as %s" % (prefix, kw, got))

        print("input check")
        for name, kw in NAMES:
            for prefix in ("", "u", "r", "ro"):
                for extra, bad in (("", False), ("density_fitting true\n", False),
                                   ("dispersion d3bj\n", False), ("excited_states 3\n", True)):
                    d = os.path.join(work, "v.qmin")
                    open(d, "w").write("charge 0\nmultiplicity 1\nmethod %s%s\nbasis 6-31G*\n%sgeometry\nH 0 0 0\nH 0 0 1\nend\n" % (prefix, kw, extra))
                    p = subprocess.run([sys.executable, os.path.join(PARSERS, "verifyinput"), "-f", d, "-c", "ECCE-QM"],
                                       env=dict(os.environ, ECCE_HOME=ROOT), capture_output=True, text=True)
                    flagged = "meta-GGA" in p.stdout
                    known = "is not a method" not in p.stdout
                    check(p.stdout.strip() != "" and known and flagged == bad,
                          "%s%s %s: %s" % (prefix, kw, extra.split()[0] if extra else "plain",
                                           "refused" if flagged else "accepted"))
    print("%d failures" % fails)
    return 1 if fails else 0


sys.exit(main())
