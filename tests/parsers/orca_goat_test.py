#!/usr/bin/env python3
"""ORCA's GOAT conformer search: the input ai.orca writes, and the ensemble file
of a real 1-propanol run (GFN2-xTB, ORCA 6.1.1) through gensub's lines and
orca.desc.  The relative energies must be those of ORCA's own table.

    tests/parsers/orca_goat_test.py
"""
import importlib.machinery
import importlib.util
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
SCRIPTS = os.path.join(REPO, "scripts", "parsers")
FIXTURE = os.path.join(HERE, "fixtures", "orca", "propanol_goat")
sys.path.insert(0, HERE)
sys.dont_write_bytecode = True
from eccejobmonitor_sim import read_desc, replay, run_parser  # noqa: E402

failures = 0


def check(ok, what):
    global failures
    print("  %s %s" % ("ok  " if ok else "FAIL", what))
    failures += not ok


def deck(category, theory, runtype="Conformer Search (GOAT)", extra=""):
    work = tempfile.mkdtemp(prefix="ecce-goat-")
    try:
        shutil.copy(os.path.join(SCRIPTS, "orca.tpl"), os.path.join(work, "t.tpl"))
        with open(os.path.join(work, "w.frag"), "w") as f:
            f.write("# frag\nnum_atoms: 3\ntitle: water\natom_info: symbol\natom_list:\n"
                    "O 0.0 0.0 0.117\nH 0.0 0.757 -0.467\nH 0.0 -0.757 -0.467\n")
        with open(os.path.join(work, "w.basis"), "w") as f:
            f.write("" if category == "SE" else "useRouteCard def2-SVP\n")
        with open(os.path.join(work, "w.param"), "w") as f:
            f.write("Category: %s\nTheory: %s\nRunType: %s\nCharge: 0\n"
                    "ChemSys.Multiplicity: 1\nES.Theory.SCF.MemorySize: 1\n%s"
                    % (category, theory, runtype, extra))
        args = ["-p", "-f"] + ([] if category == "SE" else ["-b"])
        p = subprocess.run([sys.executable, os.path.join(SCRIPTS, "ai.orca")] + args +
                           ["-n", "w", "-t", "t.tpl"], cwd=work, capture_output=True,
                           text=True, env=dict(os.environ, ECCE_HOME=REPO))
        with open(os.path.join(work, "t.tpl")) as f:
            return f.read() + p.stderr
    finally:
        shutil.rmtree(work, ignore_errors=True)


d = deck("SE", "GFN2-xTB", extra="ES.Runtype.Conformers.EnergyWindowKJ: 12.552\n")
check(re.search(r"^! XTB2 GOAT$", d, re.M), "GFN2-xTB: " + d.splitlines()[0])
check("MaxEn 3.000" in d, "12.552 kJ/mol is 3 kcal/mol")
check("%maxcore 1000" in d and "%elprop" not in d, "only memory and %goat for xtb")
d = deck("SE", "GFN-FF", extra="ES.Runtype.Conformers.Entropy: 1\n")
check(re.search(r"^! XTBFF GOAT-ENTROPY$", d, re.M), "GFN-FF, entropy: " + d.splitlines()[0])
d = deck("DFT", "RDFT", extra="ES.Theory.DFT.XCFunctionals: HF-3c\nES.Runtype.ORCA.UseCHELPG: 1\n")
check(re.search(r"^! HF-3c GOAT\b", d, re.M) and "CHELPG" not in d, "HF-3c: " + d.splitlines()[0])
check("P_MOs" not in d and "Quadrupole" not in d, "nothing asked of the first optimisation")
d = deck("DFT", "RDFT", "Geometry", "ES.Theory.DFT.XCFunctionals: B3LYP\n")
check("goat" not in d.lower() and "P_MOs" in d, "Geometry is as before")

loader = importlib.machinery.SourceFileLoader("gensub", os.path.join(REPO, "scripts", "gensub"))
spec = importlib.util.spec_from_loader("gensub", loader)
gensub = importlib.util.module_from_spec(spec)
loader.exec_module(gensub)
owner = next(c for c in vars(gensub).values() if isinstance(c, type) and hasattr(c, "orcaEnsemble"))
stub = owner.__new__(owner)
stub.v = {"inFile": "orca.orcain", "outFile": "orca.orcaout"}

work = tempfile.mkdtemp(prefix="ecce-goat-")
try:
    shutil.copy(FIXTURE + ".out", os.path.join(work, "orca.orcaout"))
    shutil.copy(FIXTURE + ".finalensemble.xyz", os.path.join(work, "orca.orcain.finalensemble.xyz"))
    with open(os.path.join(work, "orca.orcain"), "w") as f:
        f.write("%pal nprocs 2 end\n! XTB2 GOAT\n")
    out = os.path.join(work, "orca.orcaout")
    rc = subprocess.run(["sh", "-c", "(exit 3)\n" + stub.orcaEnsemble()], cwd=work).returncode
    check(rc == 3, "ORCA's exit status is kept")
    values = {"GEOMTRACE": 0, "CONFREL": [], "TE": []}
    other = []
    # The dipole and the gradient of an xTB run end without the lines other runs
    # have there; a block left open would take the ensemble with it.
    desc = read_desc(os.path.join(SCRIPTS, "orca.desc"))
    result = replay(desc, out)
    for entry, block in sorted(((e, b) for e in desc.live_entries() for b in result.delivered_for(e)),
                               key=lambda pair: pair[1].begin_line):
        text = run_parser(SCRIPTS, entry, block, (".", "Conformer Search (GOAT)", "SE", "GFN2-xTB", "0"))[0]
        other += re.findall(r"key: (DIPOLE|EGRAD\w*)", text)
        values["GEOMTRACE"] += text.count("key: GEOMTRACE")
        if "key: GEOMTRACE" in text:
            last = re.findall(r"^\s*(-?\d+\.\d+)\s+(-?\d+\.\d+)\s+(-?\d+\.\d+)\s*$", text, re.M)
        for key in ("CONFREL", "TE"):
            values[key] += [float(x) for x in re.findall(r"key: %s\n.*?values:\s*(\S+)" % key, text, re.S)]
    with open(FIXTURE + ".out") as f:
        table = [float(x) for x in re.findall(r"^\s+\d+\s+(\d\.\d{3})\s+1\s+\d+\.\d+\s+\d+\.\d+\s*$", f.read(), re.M)]
    check(len(table) == 5 and values["GEOMTRACE"] == 5, "5 structures (%d), the first optimisation left out" % values["GEOMTRACE"])
    check(len(values["CONFREL"]) == 5 and all(abs(a - b) < 0.002 for a, b in zip(values["CONFREL"][::-1], table)),
          "relative energies %s" % values["CONFREL"])
    check(not other, "no dipole or gradient of the first optimisation: %s" % other)
    check(values["TE"] and abs(values["TE"][-1] + 14.558596) < 1e-5, "the energy is the lowest conformer's: %s" % values["TE"])
    # What the program takes as the final structure: the trace's last frame.
    with open(FIXTURE + ".finalensemble.xyz") as f:
        lowest = [[round(float(x), 5) for x in line.split()[1:]] for line in f.read().splitlines()[2:14]]
    last = [[round(float(x), 5) for x in row] for row in last]
    check(values["CONFREL"][-1] == 0 and len(last) == 12 and
          all(abs(a - b) < 2e-5 for r, s in zip(last, lowest) for a, b in zip(r, s)),
          "the last frame is the lowest conformer")
finally:
    shutil.rmtree(work, ignore_errors=True)

# The whole job script: the search's lines are in a GOAT job and in no other.
if os.name != "nt":
    import pathlib
    import gensub_parity_test as parity
    root = pathlib.Path(tempfile.mkdtemp(prefix="ecce-goat-"))
    try:
        def script(name, route, config=b""):
            case = dict(name=name, stage="A", config=config, files={}, env={},
                        argv="-c ORCA -H host -Q Shell -n 2 -r /run -i input.inp -o output.out".split(),
                        params=b"", deck=route + b"\n* xyz 0 1\nHe 0 0 0\n*\n")
            got = parity.run(case, parity.REPO / "scripts/gensub", root / name)
            check(got["rc"] == 0 and got["files"], "gensub writes a script: " + name)
            return "\n".join(p.read_text(errors="replace") for p in sorted((root / name).iterdir())
                             if p.is_file() and p.name in got["files"])
        for name, route in (("goat", b"! XTB2 GOAT"), ("entropy", b"!goat-entropy XTBFF")):
            s = script(name, route)
            check("XTBEXE" in s and "rm -f input.inp.finalensemble.xyz" in s and "ECCE-ORCA-CONFORMER" in s,
                  "  with the search's lines")
        s = script("command", b"! XTB2 GOAT", b"orcacommand: /x/orca input.inp > output.out\nxtb: /y/xtb\n")
        check("ECCE-ORCA-CONFORMER" in s and 'XTBEXE="/y/xtb"' in s, "  also with a site's own command")
        for name, route in (("opt", b"! HF-3c Opt"), ("title", b"! HF-3c Opt\n# the goat molecule"),
                            ("irc", b"! HF-3c IRC # after GOAT")):
            s = script(name, route)
            check("XTBEXE" not in s and "finalensemble" not in s and "ECCE-ORCA-CONFORMER" not in s, "  without them")
    finally:
        shutil.rmtree(root, ignore_errors=True)

print("PASS" if not failures else "FAIL %d" % failures)
sys.exit(1 if failures else 0)
