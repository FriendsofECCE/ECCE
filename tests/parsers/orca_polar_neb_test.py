#!/usr/bin/env python3
"""ai.orca (#282, #471): the Polarizability tick writes "Polar 1" for an energy run;
NEB and NEB-CI write their keyword and %neb block, and only NEB-TS reads a TS guess.
Generator only."""
import os, shutil, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
PARSERS = os.path.join(REPO, "scripts", "parsers")


def deck(runtype, extra="", guess=False):
    work = tempfile.mkdtemp(prefix="ecce-orca-polar-", dir=REPO)
    try:
        shutil.copy(os.path.join(PARSERS, "orca.tpl"), os.path.join(work, "t.tpl"))
        with open(os.path.join(work, "w.frag"), "w") as f:
            f.write("# frag\nnum_atoms: 3\ntitle: water\natom_info: symbol\natom_list:\n"
                    "O 0.0 0.0 0.117\nH 0.0 0.757 -0.467\nH 0.0 -0.757 -0.467\n")
        with open(os.path.join(work, "w.basis"), "w") as f:
            f.write("useRouteCard 3-21G\n")
        with open(os.path.join(work, "w.param"), "w") as f:
            f.write("Category: SCF\nTheory: RHF\nRunType: %s\nCharge: 0\n"
                    "ChemSys.Multiplicity: 1\nES.Runtype.NEB.Images: 6\n%s" % (runtype, extra))
        for name in ("neb_product.xyz",) + (("neb_guess.xyz",) if guess else ()):
            with open(os.path.join(work, name), "w") as f:
                f.write("3\n\nO 0 0 0\nH 0 0.8 -0.5\nH 0 -0.8 -0.5\n")
        p = subprocess.run(["python3", os.path.join(PARSERS, "ai.orca"), "-p", "-f", "-b",
                            "-n", "w", "-t", "t.tpl"], cwd=work, capture_output=True,
                           text=True, env=dict(os.environ, ECCE_HOME=REPO))
        out = open(os.path.join(work, "t.tpl")).read()
        return out, p.stderr
    finally:
        shutil.rmtree(work, ignore_errors=True)


fails = 0
if os.environ.get("DBG"): print(deck("Energy", "ES.Runtype.ORCA.UsePolarizability: 1\n")); sys.exit()
def check(label, ok):
    global fails
    print(("ok   " if ok else "FAIL ") + label)
    fails += 0 if ok else 1

d, e = deck("Energy")
check("no Polar without the tick", "Polar 1" not in d)
d, e = deck("Energy", "ES.Runtype.ORCA.UsePolarizability: 1\n")
check("Polar 1 for an energy run with the tick", "Polar 1" in d)
d, e = deck("Vibration", "ES.Runtype.ORCA.UsePolarizability: 1\n")
check("Polar 1 once for a frequency run with the tick", d.count("Polar 1") == 1)
for rt, kw in (("Transition State (NEB)", "NEB"), ("Transition State (NEB-CI)", "NEB-CI"),
               ("Transition State (NEB-TS)", "NEB-TS")):
    d, e = deck(rt, guess=True)
    check(rt + ": keyword", ("! " in d) and (" %s\n" % kw in d or " %s " % kw in d))
    check(rt + ": %neb block with images", "NEB_End_XYZFile" in d and "Nimages 6" in d)
    check(rt + ": TS guess only for NEB-TS", ("NEB_TS_XYZFile" in d) == (kw == "NEB-TS"))
with open(os.path.join(REPO, "tests/parsers/fixtures/orca/hcn_nebci_MEP_trj.xyz")) as f:
    trj = f.read()
p = subprocess.run(["python3", os.path.join(PARSERS, "orca.nebgeom"), ".", "Transition State (NEB-CI)",
                    "SCF", "RHF", "0"], input=trj, capture_output=True, text=True)
check("a real NEB-CI path: 6 images of 3 atoms", p.stdout.count("key: IRCGEOM") == 6)
check("the images' coordinates are the file's",
      all(" ".join(line.split()[1:]) in p.stdout for line in trj.split("\n") if len(line.split()) == 4))
sys.exit(1 if fails else 0)
