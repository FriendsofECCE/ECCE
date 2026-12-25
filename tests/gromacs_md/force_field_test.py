#!/usr/bin/env python3
"""The settings of a force field, from Prepare to the run input of the next tasks (#1507).

Trp-cage goes through the real md.gmxprep, gromacs.launchpp and job script with
GROMOS 53A6 and with AMBER ff99SB-ILDN.  The three run tasks then start from an
editor's default model, as when their editor opens: gmx_run_lines.py, md.gmxtask,
gromacs.launchpp and gmx grompp.  With GROMOS the run input has 1.4 nm, and all
bonds constrained when the atoms move; with AMBER nothing is written or taken over
and the .mdp is that of the default model.

Exit status 77 (CTest SKIP) without gmx.
"""
import os
import re
import shutil
import sys
import tempfile
from pathlib import Path

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import run_lines_test as lines  # noqa: E402
import run_tests as rt  # noqa: E402
from run_tests import check, run  # noqa: E402

RECIPE = "SOURCE=protein\nFF=%s\nWATER=%s\nBOX=dodecahedron\nDIST=1.0\nCONC=0\n"


def grompp(gmx, folder, top, conf, xml):
    """What GROMACS itself understood of a task: its mdout.mdp."""
    rc, deck = run([os.path.join(rt.PARSERS, "md.gmxtask")], input=xml.encode())
    folder.mkdir()
    (folder / "gromacs.mdp").write_text(deck)
    for f in top.parent.glob("*.itp"):
        shutil.copy(f, folder)
    shutil.copy(top, folder / "topol.top")
    shutil.copy(conf, folder / "conf.gro")
    (folder / "postParams").write_text("inputFile: gromacs.mdp\nnumProcs: 1\nrunDir: %s\n" % folder)
    rc, out = run([os.path.join(rt.PARSERS, "gromacs.launchpp"), "-p", "postParams"], cwd=folder)
    check(rc == 0 and "accepted" in out, "  Launch accepts it%s" % ("" if rc == 0 else ": " + out[-600:]))
    rc, out = run([gmx, "grompp", "-f", "gromacs.mdp", "-maxwarn", "5"], cwd=folder)
    if not check(rc == 0, "  grompp reads it"):
        print(out[-1500:])
        return deck, {}
    return deck, {m[1].lower().replace("_", "-"): m[2].strip() for m in
                  re.finditer(r"(?m)^([\w-]+)\s*=\s*([^;\n]*)", (folder / "mdout.mdp").read_text())}


def main():
    gmx = rt.find_gmx()
    if gmx is None:
        print("SKIP: gmx is not installed")
        return 77
    base = os.path.expanduser("~/.cache")
    os.makedirs(base, exist_ok=True)
    tmp = Path(tempfile.mkdtemp(prefix="gmx-ff-", dir=base))
    try:
        home = rt.Home(str(tmp), gmx)
        pdb = os.path.join(rt.FIXTURES, "1l2y.pdb")
        for ff, water in (("gromos53a6", "spc"), ("amber99sb-ildn", "tip3p")):
            own = ff.startswith("gromos")
            rundir = rt.prepare(gmx, home, str(tmp), ff, RECIPE % (ff, water), pdb)
            if rundir is None:
                return 1
            top = Path(rundir) / "topol.top"
            text = top.read_text()
            check(("; ECCE-RUN all rvdw = 1.4" in text) == own and ("ECCE-RUN" in text) == own,
                  "%s: the topology %s" % (ff, "has its settings" if own else "has no settings"))
            for task in ("optimize", "equilibrate", "dynamics"):
                print("== %s, %s" % (ff, task))
                work = tmp / (ff + "-" + task)
                work2 = tmp / "take"
                work2.mkdir(exist_ok=True)
                rc, said, xml = lines.take(work2, task, top)
                check(rc == 0 and bool(xml) == own, "  %s" % ("settings taken over" if own else "nothing taken over"))
                default = lines.model(task)
                deck, got = grompp(gmx, work, top, Path(rundir) / "ion.gro", xml or default)
                cut = 1.4 if own else 0.9
                bonds = "all-bonds" if own and task != "optimize" else "h-bonds"
                print("  rvdw %s, rcoulomb %s, constraints %s" % tuple(got.get(k) for k in ("rvdw", "rcoulomb", "constraints")))
                check(float(got.get("rvdw", 0)) == float(got.get("rcoulomb", 0)) == cut, "  cut-offs of %g nm" % cut)
                check(got.get("constraints") == bonds, "  constraints = " + bonds)
                say = lines.told(lines.gmx_check.read_mdp(work / "gromacs.mdp"), top)
                check(not say, "  Verify has nothing against it" + say)
                if own:
                    plain = lines.mdp(work2, default)
                    check("cut-off of 1.4 nm, this run has 0.9 nm" in lines.told(plain, top),
                          "  and tells the default 0.9 nm")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print("FAILED" if rt.failures else "OK")
    return 1 if rt.failures else 0


if __name__ == "__main__":
    sys.exit(main())
