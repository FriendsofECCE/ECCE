#!/usr/bin/env python3
"""ai.orca warns when analytic Raman meets a B88-exchange functional (#1378):
ORCA 6.1.1 stops at its input check for that pair. No warning for a functional
without B88, for Numerical frequencies, or without Raman. Generator only."""
import os, shutil, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
PARSERS = os.path.join(REPO, "scripts", "parsers")


def stderr(func, method, raman):
    work = tempfile.mkdtemp(prefix="ecce-orca-b88-")
    try:
        shutil.copy(os.path.join(PARSERS, "orca.tpl"), os.path.join(work, "t.tpl"))
        with open(os.path.join(work, "w.frag"), "w") as f:
            f.write("# frag\nnum_atoms: 3\ntitle: water\natom_info: symbol\natom_list:\n"
                    "O 0.0 0.0 0.117\nH 0.0 0.757 -0.467\nH 0.0 -0.757 -0.467\n")
        with open(os.path.join(work, "w.basis"), "w") as f:
            f.write("useRouteCard def2-SVP\n")
        with open(os.path.join(work, "w.param"), "w") as f:
            f.write("Category: DFT\nTheory: RDFT\nRunType: Vibration\nCharge: 0\n"
                    "ChemSys.Multiplicity: 1\nES.Theory.DFT.XCFunctionals: %s\n"
                    "ES.Runtype.Vibration.UseRaman: %s\n"
                    "ES.Runtype.Vibration.Method: %s\n" % (func, raman, method))
        p = subprocess.run(["python3", os.path.join(PARSERS, "ai.orca"), "-p", "-f", "-b",
                            "-n", "w", "-t", "t.tpl"], cwd=work, capture_output=True,
                           text=True, env=dict(os.environ, ECCE_HOME=REPO))
        return p.stderr
    finally:
        shutil.rmtree(work, ignore_errors=True)


fails = 0
for func, method, raman, warns in (
        ("B3LYP", "Analytic", "1", True),
        ("BLYP", "Analytic", "1", True),
        ("BP86", "Analytic", "1", True),
        ("B3LYP-D3", "Analytic", "1", True),
        ("PBE0", "Analytic", "1", False),
        ("CAM-B3LYP", "Analytic", "1", False),
        ("B3LYP", "Numerical", "1", False),
        ("B3LYP", "Analytic", "0", False)):
    err = stderr(func, method, raman)
    got = "ai.orca warning [Polar]" in err and "B88" in err
    ok = got == warns
    print("  %s %-10s %-9s raman=%s warns=%s" % ("ok  " if ok else "FAIL", func, method, raman, got))
    fails += not ok
print("PASS" if not fails else "FAIL %d" % fails)
sys.exit(1 if fails else 0)
