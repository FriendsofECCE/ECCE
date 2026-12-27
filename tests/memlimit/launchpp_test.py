#!/usr/bin/env python3
"""Memory per core asked by an input against what a node gives: the launch
scripts warn (ECCE-LAUNCH-WARNING) and never stop the launch."""
import os, subprocess, sys, tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), os.pardir, os.pardir))
PARSERS = os.path.join(ROOT, "scripts", "parsers")
FROM = "the job script header (--mem-per-cpu=2500M)"
fails = 0


def check(ok, what):
    global fails
    print("  %s %s" % ("ok  " if ok else "FAIL", what))
    fails += not ok


def run(script, deck, procs, limit, extra=()):
    with tempfile.TemporaryDirectory() as work:
        open(os.path.join(work, "in.deck"), "w").write(deck)
        lines = ["inputFile: in.deck", "numProcs: %d" % procs, "numNodes: 1", "runDir: /r",
                 "machineName: fake.example.org"]
        if limit:
            lines += ["memPerCoreMB: %d" % limit, "memLimitFrom: " + FROM, "machineRef: FakeAMD"]
        lines += list(extra)
        open(os.path.join(work, "postParams"), "w").write("\n".join(lines) + "\n")
        p = subprocess.run([sys.executable, os.path.join(PARSERS, script), "-p", "postParams"],
                           cwd=work, capture_output=True, text=True)
        return p.returncode, p.stdout


ORCA = "! B3LYP def2-SVP\n%maxcore 4000\n* xyz 0 1\nH 0 0 0\nH 0 0 0.74\n*\n"
G16 = "%Mem=12GB\n#P B3LYP/6-31G* SP\n\nt\n\n0 1\nH 0 0 0\nH 0 0 0.74\n\n"
NW = "start t\nmemory 4 gb\ngeometry\nH 0 0 0\nH 0 0 0.74\nend\nbasis\n* library 6-31g\nend\ntask scf\n"


def main():
    rc, out = run("orca.launchpp", ORCA, 4, 2500)
    check(rc == 0 and "ECCE-LAUNCH-WARNING" in out and
          "ORCA asks for 4000 MB per core (%maxcore); the nodes of FakeAMD give 2500 MB, from " + FROM in out
          and "at most 2 GB" in out, "ORCA: 4000 MB per core against 2500 MB warns")
    rc, out = run("orca.launchpp", ORCA.replace("4000", "2000"), 4, 2500)
    check(rc == 0 and "ECCE-LAUNCH-WARNING" not in out, "ORCA: 2000 MB per core is quiet")
    rc, out = run("orca.launchpp", ORCA, 4, 0)
    check(rc == 0 and out.strip() == "", "ORCA: no limit known, no warning")
    rc, out = run("gaussian-16.launchpp", G16, 4, 2500)
    check(rc == 0 and "Gaussian 16 asks for 3000 MB per core" in out, "Gaussian 16: 12 GB on 4 cores warns")
    rc, out = run("gaussian-16.launchpp", G16, 8, 2500)
    check(rc == 0 and "ECCE-LAUNCH-WARNING" not in out, "Gaussian 16: 12 GB on 8 cores is quiet")
    rc, out = run("gaussian-16.launchpp", G16.replace("%Mem=12GB\n", ""), 1, 2500)
    check(rc == 0 and "ECCE-LAUNCH-WARNING" not in out, "Gaussian 16 without %mem is quiet")
    rc, out = run("nwchem.launchpp", NW, 2, 2500)
    check(rc == 0 and "NWChem asks for 4000 MB per core" in out, "NWChem: memory 4 gb per process warns")
    rc, out = run("nwchem.launchpp", NW.replace("memory 4 gb\n", ""), 2, 2500)
    check(rc == 0 and "ECCE-LAUNCH-WARNING" not in out, "NWChem without memory is quiet")

    # NBO 6/7 are separate programs (#1567): a warning when the machine's
    # Gaussian 16 entry does not name one; the built-in NBO never warns.
    nbo7 = G16.replace("SP\n", "SP Pop=(NBO7,savenbos,full)\n")
    rc, out = run("gaussian-16.launchpp", nbo7, 1, 0, ["codeSetup: "])
    check(rc == 0 and out.count("ECCE-LAUNCH-WARNING") == 1 and "asks for NBO 7" in out
          and "Built-in" in out, "Gaussian 16: NBO 7 on a machine that names none warns")
    rc, out = run("gaussian-16.launchpp", nbo7, 4, 2500, ["codeSetup: "])
    check(rc == 0 and out.count("ECCE-LAUNCH-WARNING") == 1 and "asks for NBO 7" in out
          and "3000 MB per core" in out, "Gaussian 16: NBO and memory warnings under one marker")
    rc, out = run("gaussian-16.launchpp", nbo7, 1, 0, ["codeSetup: PATH /opt/nbo7/bin "])
    check(rc == 0 and "ECCE-LAUNCH-WARNING" not in out, "Gaussian 16: NBO 7 named in the environment is quiet")
    rc, out = run("gaussian-16.launchpp", nbo7, 1, 0)
    check(rc == 0 and "ECCE-LAUNCH-WARNING" not in out, "Gaussian 16: no codeSetup (older ECCE) is quiet")
    rc, out = run("gaussian-16.launchpp", G16.replace("SP\n", "SP Pop=(NBO,full)\n"), 1, 0, ["codeSetup: "])
    check(rc == 0 and "ECCE-LAUNCH-WARNING" not in out, "Gaussian 16: built-in NBO is quiet")
    print("FAILED: %d" % fails if fails else "all passed")
    return 1 if fails else 0


sys.exit(main())
