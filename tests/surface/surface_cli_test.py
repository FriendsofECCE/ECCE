#!/usr/bin/env python3
"""ecce-surface (#1332): benzene and a protein against stored `gmx sasa` values
(GROMACS 2025.2, same radii, probe 1.4 A, 5000 dots), the ways to choose atoms,
and a calculation folder.  Usage: surface_cli_test.py ecce-surface"""
import json
import math
import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
PROGRAM = os.path.abspath(sys.argv[1])
failures = 0


def check(what, good, detail=""):
    global failures
    print("%-4s %s %s" % ("ok" if good else "FAIL", what, detail))
    failures += not good


def near(what, got, want, percent=1.0):
    off = 100 * (got - want) / want
    check(what, abs(off) <= percent, "%.2f, expected %.2f (%+.2f %%)" % (got, want, off))


with tempfile.TemporaryDirectory() as tmp:
    env = dict(os.environ, ECCE_HOME=ROOT, ECCE_REALUSERHOME=tmp)

    def run(*args):
        p = subprocess.run([PROGRAM] + list(args), env=env, capture_output=True, text=True)
        return p.returncode, p.stdout, p.stderr

    def one(*args):
        rc, out, err = run("--json", *args)
        if rc:
            sys.exit("ecce-surface %s: %s" % (" ".join(args), err))
        return json.loads(out)[0]

    benzene = os.path.join(tmp, "benzene.xyz")
    with open(benzene, "w") as f:
        f.write("12\nbenzene\n")
        for r, e in ((1.397, "C"), (2.481, "H")):
            for i in range(6):
                f.write("%s %.6f %.6f 0\n" % (e, r * math.cos(i * math.pi / 3), r * math.sin(i * math.pi / 3)))
    for radii, area, volume in (("bondi", 244.0, 326), ("ecce", 224.9, 283)):
        r = one(benzene, "--radii", radii)
        near("benzene, %s radii: accessible area" % radii, r["sas"]["area"], area)
        near("benzene, %s radii: accessible volume" % radii, r["sas"]["volume"], volume)
        check("the set is named", r["radii_set"].lower() == radii, r["radii_set"])
    r = one(benzene, "--select", "1-6")
    near("a fragment in the molecule", r["selection"]["in_structure"], r["sas"]["elements"]["C"], 1e-3)
    check("a fragment alone has more area", r["selection"]["alone"] > 2 * r["selection"]["in_structure"])

    protein = os.path.join(ROOT, "tests/dock/fixtures/1hvr-receptor.pdb")
    for radii, area, volume in (("bondi", 9950.9, 37570), ("ecce", 10447.2, 35519)):
        r = one(protein, "--radii", radii, "--atoms", "--residues", "--sas-only")
        near("protein, %s radii: accessible area" % radii, r["sas"]["area"], area)
        near("protein, %s radii: accessible volume" % radii, r["sas"]["volume"], volume)
        for what in ("elements", "per_atom", "residues"):
            v = r["sas"][what].values() if what == "elements" else \
                [a["sas"] if what == "per_atom" else a[1] for a in r[what]]
            near("  its %s add up" % what, sum(v), r["sas"]["area"], 0.01)
        near("  polar and apolar add up", r["sas"]["polar"] + r["sas"]["apolar"], r["sas"]["area"], 0.01)

    fixture = os.path.join(ROOT, "tests/modiagram/fixtures/orca-agnh3")
    r = one(fixture)
    check("a calculation folder", r["atoms"] == 9 and r["sas"]["polar"] > 0)
    #  The last step counts, not the structure as set up.
    calc = os.path.join(tmp, "calc")
    os.makedirs(calc + "/Parameters")
    os.makedirs(calc + "/Props")
    with open(calc + "/Parameters/chemsys.mvm", "w") as f, open(os.path.join(fixture, "Parameters/chemsys.mvm")) as g:
        f.write(g.read())
    far = " ".join("%d 0 0" % (50 * i) for i in range(9))

    def trace(units, last):
        with open(calc + "/Props/GEOMTRACE", "w") as f:
            f.write('<tsvectable rows="9" columns="3"%s><step number="1">%s</step><step number="2">%s</step></tsvectable>'
                    % (units, "0 " * 27, last))
    trace("", far)
    r = one(calc)
    apart = sum(n * 4 * math.pi * (r["radii"][e] + 1.4) ** 2 for e, n in (("Ag", 1), ("N", 2), ("H", 6)))
    near("the last geometry is used", r["sas"]["area"], apart, 0.01)
    pair = " ".join("%.10f 0 0" % (x / 0.52917724924) for x in [0, 0.74084815] + [50 * i for i in range(1, 8)])
    trace(' units="Bohr"', pair)
    bohr = one(calc)["sas"]["area"]
    trace(' units="Hartree"', " ".join("%.10f 0 0" % x for x in [0, 0.74084815] + [50 * i for i in range(1, 8)]))
    near("a geometry in bohr is converted", bohr, one(calc)["sas"]["area"], 0.01)
    trace(' units="furlong"', far)
    check("an unknown unit is refused", "furlong" in run(calc)[2])
    trace("", far)

    def table(*args):
        p = subprocess.run([sys.executable, os.path.join(ROOT, "scripts/ecce_qsar.py"), "table", "--json"] + list(args),
                           env=dict(env, ECCE_SURFACE=PROGRAM), capture_output=True, text=True, check=True)
        t = json.loads(p.stdout)
        return dict(zip([c["name"] if isinstance(c, dict) else c for c in t["columns"]], t["rows"][0]))
    #  QSAR takes Bondi's radii, whatever the user has set in the Periodic Table.
    r = one(calc, "--radii", "bondi")
    row = table(calc, "--groups", "surface")
    check("QSAR has the same area", row["SAS_area"] == r["sas"]["area"] and row["SAS_polar"] == r["sas"]["polar"]
          and row["SES_volume"] == r["ses"]["volume"], str(row))
    before = one(calc)["sas"]["area"]
    for d in (tmp, tmp + "/.ECCE"):
        os.makedirs(d, exist_ok=True)
        with open(d + "/AtomicRadii", "w") as f:
            f.write("Ag: 3.0 1.5 1.2\nN: 2.5 0.7 1.2\nH: 2.0 0.3 1.2\n")
    check("the user's own radii change the area with ECCE's set", one(calc)["sas"]["area"] > before + 100)
    check("but not the QSAR columns", table(calc, "--groups", "surface") == row)
    check("the default QSAR table has no new columns", "SAS_area" not in table(calc))

    rc, out, err = run("--json", "nothing-here.pdb", benzene)
    check("a file that is missing is named, the others are done",
          rc == 1 and "nothing-here.pdb" in err and len(json.loads(out)) == 1)
    check("a negative probe is refused", run(benzene, "--probe", "-1")[0] == 2)
    check("a selection without atoms is refused", run(benzene, "--select", "40")[0] == 1)
sys.exit(1 if failures else 0)
