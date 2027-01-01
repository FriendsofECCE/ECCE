#!/usr/bin/env python3
"""GROMACS Prepare, source "Box of molecules" packed at launch (#1548).

gmx_box.pack(): the counts, the edge, the distance between molecules, the same
box for the same seed, and a refusal when the molecules do not fit.  The recipe
of md.gmxprep carries the coordinates, so the job runs no insert-molecules; a
recipe written before (MOL= lines) is left to the job.  With --gmx, where gmx
is on the PATH (status 77 otherwise): gmx grompp takes the packed system, and a
Prepare job of a box runs no insert-molecules.  A box too dense keeps what fits
and Launch warns.

    tests/gromacs_md/pack_test.py [-v] [--gmx]
"""

import base64
import os
import shutil
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "..", "..", "scripts", "parsers"))

import gmx_box  # noqa: E402
import run_tests as rt  # noqa: E402
from run_tests import check, run  # noqa: E402

METHANOL = ("[ atomtypes ]\nXC 15.035 0.0 A 0.375 0.815\nXO 15.999 0.0 A 0.302 0.773\nXH 1.008 0.0 A 0.0 0.0\n"
            "[ moleculetype ]\nMOH 2\n[ atoms ]\n1 XC 1 MOH C 1 0.265 15.035\n2 XO 1 MOH O 1 -0.700\n"
            "3 XH 1 MOH H 1 0.435\n[ bonds ]\n1 2 1 0.143 260000\n2 3 1 0.0945 460000\n"
            "[ angles ]\n1 2 3 1 108.5 460\n"
            "=GRO=\nmethanol\n3\n    1MOH      C    1   0.000   0.000   0.000\n"
            "    1MOH      O    2   0.143   0.000   0.000\n    1MOH      H    3   0.173   0.090   0.000\n"
            "   1.0 1.0 1.0\n")
MOL = base64.b64encode(METHANOL.encode()).decode()
CASES = [("argon", dict(N1="500", RHO="1.40"), {}),
         ("brine", dict(KIND1="water", N1="900", KIND2="salt", N2="16", RHO="1.03"), dict(water="spce")),
         ("tip4p and helium", dict(KIND1="water", N1="400", RHO="0.997", KIND2="lj", N2="4"),
          dict(ff="oplsaa", water="tip4p")),
         ("tip5p", dict(KIND1="water", N1="300", RHO="0.997"), dict(water="tip5p")),
         ("methanol by fraction", dict(KIND1="water", AMOUNT="fraction", N1="500", X2="0.2", KIND2="mol",
                                       RHO="0.94", MOL2=MOL), dict(water="spce")),
         ("argon by edge", dict(N1="200", SIZEBY="edge", EDGE="3.0"), {}),
         ("salt alone", dict(KIND1="salt", N1="120", RHO="1.0"), {}),
         ("lj with a vacuum", dict(N1="200", RHO="1.40", VACUUM="4"), {})]


def parts(lines):
    """The coordinates, the counts and the topology a recipe gives the job."""
    gro = [l[6:] for l in lines if l.startswith("GRO=0 ")]
    placed = [l[7:].split() for l in lines if l.startswith("PLACED=")]
    top = [l[4:] for l in lines if l.startswith("TOP=")]
    return gro, [(n, int(c)) for n, c in placed], top


def closest(gro, species, edge):
    """The shortest distance between atoms of two molecules, and its pair's
    smallest allowed distance, by brute force."""
    radius = {}
    for s in species:
        radius[s["gro"][2][5:10].strip()] = s["radius"] or gmx_box.CONTACT
    atoms = [(int(l[:5]), l[5:10].strip(), [float(l[20 + 8 * k:28 + 8 * k]) for k in range(3)])
             for l in gro[2:-1]]
    worst = (1e9, 0)
    for i, (mi, ri, p) in enumerate(atoms):
        for mj, rj, q in atoms[:i]:
            if mi == mj:
                continue
            d = sum(((a - b + edge / 2) % edge - edge / 2) ** 2 for a, b in zip(p, q)) ** 0.5
            allowed = radius[ri] + radius[rj]
            if d - allowed < worst[0] - worst[1]:
                worst = (d, allowed)
    return worst


def packing():
    for name, keys, kw in CASES:
        species, edge, rho, top, more = gmx_box.build(keys, **kw)
        lines = gmx_box.recipe(species, edge, rho, top, more)
        gro, placed, _ = parts(lines)
        want = [(s["name"], s["n"]) for s in species]
        atoms = sum(s["n"] * s["atoms"] for s in species)
        check(placed == want and int(gro[1]) == atoms == len(gro) - 3,
              "%s: %s, %d atoms" % (name, placed, atoms))
        check(gro[-1] == "%10.5f%10.5f%10.5f" % (edge, edge, edge), "%s: the edge stays %.5f nm" % (name, edge))
        check(not any(l.startswith(("MOL=", "EDGE=")) for l in lines) and "SOLVATE=0" in lines,
              "%s: nothing left for insert-molecules" % name)
        if atoms <= 1600:
            d, allowed = closest(gro, species, edge)
            # the .gro keeps three decimals
            check(d > allowed - 0.002, "%s: atoms of two molecules %.3f nm apart, %.3f allowed" % (name, d, allowed))
    species, edge, rho, top, more = gmx_box.build(CASES[1][1], **CASES[1][2])
    same = gmx_box.pack(species, edge, seed=5) == gmx_box.pack(species, edge, seed=5)
    check(gmx_box.pack(species, edge)[1] == [s["n"] for s in species], "all of them fit: the counts asked for")
    check(same and gmx_box.pack(species, edge, seed=5) != gmx_box.pack(species, edge, seed=6),
          "the same seed gives the same box, another seed another")
    # too dense: as many as fit, said before the job (warn, never block)
    for keys, name, want in ((dict(N1="300", RHO="14"), "AR", 300),
                             (dict(KIND1="mol", N1="200", MOL1=MOL, SIZEBY="edge", EDGE="1.2"), "MOH", 200)):
        lines = gmx_box.recipe(*gmx_box.build(keys))
        gro, placed, _ = parts(lines)
        warn = [l[5:] for l in lines if l.startswith("WARN=")]
        got = placed[0][1] if placed else 0
        check(0 < got < want and placed == [(name, got)] and int(gro[1]) == len(gro) - 3 == got * (3 if name == "MOH" else 1)
              and warn and ("Only %d of the %d %s molecules fit" % (got, want, name)) in warn[0]
              and "lower density" in warn[0] and ("%d %s in a cube" % (got, name)) in lines[0],
              "too dense: %s packed, said: %s" % (placed, warn and warn[0]))
    # two kinds, the second short: the first stays whole
    lines = gmx_box.recipe(*gmx_box.build(dict(KIND1="salt", N1="10", KIND2="lj", N2="2000", SIZEBY="edge", EDGE="2.0")))
    gro, placed, _ = parts(lines)
    check(placed[:2] == [("NA", 10), ("CL", 10)] and 0 < placed[2][1] < 2000 and "of the 2000 HE" in "".join(lines)
          and int(gro[1]) == 20 + placed[2][1], "the last kind short: %s" % placed)
    # A fresh test home has no ~/.cache yet.
    os.makedirs(os.path.expanduser("~/.cache"), exist_ok=True)
    with tempfile.TemporaryDirectory(dir=os.path.expanduser("~/.cache")) as d:
        rc, out = run([os.path.join(rt.PARSERS, "md.gmxprep")], input=b"SOURCE=box\nBOXN1=300\nBOXRHO=14\n")
        check(rc == 0 and "\nWARN=Only " in out and "\nPLACED=AR " in out, "md.gmxprep packs a box too dense and warns")
        with open(os.path.join(d, "gromacs.gmxprep"), "w") as h:
            h.write(out)
        with open(os.path.join(d, "postParams"), "w") as h:
            h.write("inputFile: gromacs.gmxprep\nrunDir: %s\n" % d)
        rc, out = run([os.path.join(rt.PARSERS, "gromacs.launchpp"), "-p", "postParams"], cwd=d)
        check(rc == 0 and "ECCE-LAUNCH-WARNING" in out and "Only " in out and "lower density" in out,
              "Launch shows the warning before the job, and does not stop")
    rc, out = run([os.path.join(rt.PARSERS, "md.gmxprep")], input=b"SOURCE=box\nBOXN1=50\nBOXRHO=1.4\n")
    check(rc == 0 and "PLACED=AR 50" in out and "\nMOL=" not in out, "md.gmxprep writes the coordinates")
    # what is larger than travels well in a recipe is still packed in the job
    keep = gmx_box.MAX_PLACED
    gmx_box.MAX_PLACED = 100
    try:
        lines = gmx_box.recipe(*gmx_box.build(dict(N1="101", RHO="1.4")))
    finally:
        gmx_box.MAX_PLACED = keep
    check("MOL=1 AR 101 0.1362" in lines and "EDGE=1.68518" in lines and not parts(lines)[0],
          "above MAX_PLACED the job packs, as before")


def grompp(gmx, tmp):
    mdp = os.path.join(tmp, "em.mdp")
    with open(mdp, "w") as h:
        h.write("integrator = steep\nnsteps = 10\nrvdw = 0.9\nrcoulomb = 0.9\ncoulombtype = PME\n")
    # the last: fewer fit, and [ molecules ] must say how many did
    for i, (name, keys, kw) in enumerate(CASES + [("argon too dense", dict(N1="2000", RHO="4"), {})]):
        d = os.path.join(tmp, "case%d" % i)
        os.makedirs(d)
        gro, placed, top = parts(gmx_box.recipe(*gmx_box.build(keys, **kw)))
        if "VACUUM" in keys:
            continue                          # the job lengthens the box; grompp of the slab is box_test's
        with open(os.path.join(d, "conf.gro"), "w") as h:
            h.write("\n".join(gro) + "\n")
        with open(os.path.join(d, "topol.top"), "w") as h:
            h.write("\n".join(top) + "\n\n[ system ]\nBox of molecules\n\n[ molecules ]\n")
            h.write("".join("%s %d\n" % p for p in placed))
        rc, out = run([gmx, "grompp", "-f", mdp, "-c", "conf.gro", "-p", "topol.top", "-o", "em.tpr",
                       "-maxwarn", "1"], cwd=d)
        check(rc == 0, "gmx grompp takes the packed %s" % name)
        if rc:
            print(out[-800:])
    home = rt.Home(tmp, gmx)
    dummy = os.path.join(tmp, "none.pdb")
    open(dummy, "w").close()
    d = rt.prepare(gmx, home, tmp, "brine", "SOURCE=box\nWATER=spce\nBOXKIND1=water\nBOXN1=300\n"
                   "BOXKIND2=salt\nBOXN2=4\nBOXRHO=1.03\n", dummy)
    log = open(os.path.join(tmp, "run-prep-brine", "gromacs.gmxlog"), errors="replace").read()
    check(d is not None and "gmx insert-molecules" not in log and "Added " not in log
          and rt.molecules(os.path.join(d, "ecceSession.gmxtop")) == {"SOL": 300, "NA": 4, "CL": 4},
          "a Prepare job of a new box runs no insert-molecules")


def main():
    rt.verbose = "-v" in sys.argv
    if "--gmx" not in sys.argv:
        packing()
        print("%d failure(s)" % len(rt.failures))
        return 1 if rt.failures else 0
    gmx = rt.find_gmx()
    if gmx is None:
        print("no gmx: skipped")
        return 77
    base = os.path.expanduser("~/.cache")
    os.makedirs(base, exist_ok=True)
    tmp = tempfile.mkdtemp(prefix="gmx-pack-", dir=base)
    try:
        grompp(gmx, tmp)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print("%d failure(s)" % len(rt.failures))
    return 1 if rt.failures else 0


if __name__ == "__main__":
    sys.exit(main())
