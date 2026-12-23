#!/usr/bin/env python3
"""The ion charges of ecce-gmxanalysis conductivity (#484): from the topology of the stored
NaCl run, scaled charges rounded to the formal ones, typed, and assumed when the run does not
say.  SKIPs (77) without gmx."""
import argparse
import os
import shutil
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(HERE)), "scripts"))
PULL = os.path.join(os.path.dirname(HERE), "apps", "fixtures", "umbrella-nacl", "pull")
failed = 0


def check(ok, what):
    global failed
    print("%s %s" % ("ok  " if ok else "FAIL", what))
    failed += not ok


def main():
    if not shutil.which("gmx"):
        return 77
    import ecce_gmxanalysis as g
    work = tempfile.mkdtemp(dir=os.getcwd())
    try:
        gmx = g.Gmx("gmx", work, 1)
        extra = {}
        atoms = g.read_topology(gmx, os.path.join(PULL, "topol.tpr"), extra)
        q = extra["charges"]
        check(len(q) == len(atoms) == len(extra["molecule"]), "a charge and a molecule for every atom")
        na, cl = [i + 1 for i, a in enumerate(atoms) if a[2] in ("NA", "CL")][:2]
        check(q[na - 1] == 1.0 and q[cl - 1] == -1.0, "sodium +1, chloride -1 from the topology")

        run = g.GromacsRun(gmx, "x.xtc", atoms, extra)
        res = {"notes": []}
        ns = argparse.Namespace(charge_ref=None, charge_sel=None)
        run.ions(ns, atoms, [na], [cl], res)
        check("+1" in res["notes"][-1] and "-1" in res["notes"][-1] and "from the topology" in res["notes"][-1],
              "note: " + res["notes"][-1])

        scaled = dict(extra, charges=[0.8 * x for x in q])
        res = {"notes": []}
        ions = open(g.GromacsRun(gmx, "x.xtc", atoms, scaled).ions(ns, atoms, [na], [cl], res)).read()
        check(ions.split()[1] == "1" and "scaled" in res["notes"][-1] and "0.8" in res["notes"][-1],
              "scaled 0.8 is used as +1 and says so")

        res = {"notes": []}
        ions = open(run.ions(argparse.Namespace(charge_ref=2.0, charge_sel=None), atoms, [na], [cl], res)).read()
        check(ions.split()[1] == "2" and "+2" in res["notes"][-1],
              "typed charge wins: " + res["notes"][-1])

        none = g.GromacsRun(gmx, "x.xtc", atoms, {})
        res = {"notes": []}
        none.ions(ns, atoms, [na], [cl], res)
        check("ASSUMED" in res["notes"][-1], "a run without charges says they were assumed")
    finally:
        shutil.rmtree(work)
    return 1 if failed else 0


sys.exit(main())
