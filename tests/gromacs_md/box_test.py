#!/usr/bin/env python3
"""GROMACS Prepare, source "Box of molecules" (#543).

The amounts, the edge and the refusals of gmx_box.py against numbers worked
out here; then real boxes through md.gmxprep, gromacs.launchpp and gensub's job
script, judged by gmx: liquid argon that stays liquid in a short run, NaCl in
water by numbers, a mole fraction, a molecule from its own .itp and .gro, and a
density that cannot be reached (packed short with a warning at launch, #1548).

    tests/gromacs_md/box_test.py [-v] [--no-gmx]
"""

import base64
import math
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

AVOGADRO = 6.02214076e23
METHANOL_ITP = """; a united-atom methanol
[ defaults ]
1 2 yes 0.5 0.8333
[ atomtypes ]
; name mass charge ptype sigma epsilon
XC 15.035 0.0 A 0.375 0.815
XO 15.999 0.0 A 0.302 0.773
XH 1.008 0.0 A 0.0 0.0
[ moleculetype ]
MOH 2
[ atoms ]
1 XC 1 MOH C 1 0.265
2 XO 1 MOH O 1 -0.700
3 XH 1 MOH H 1 0.435
[ bonds ]
1 2 1 0.143 260000
2 3 1 0.0945 460000
[ angles ]
1 2 3 1 108.5 460
#ifdef POSRES
#include "posre_MOH.itp"
#endif
"""
METHANOL_GRO = """methanol
3
    1MOH      C    1   0.000   0.000   0.000
    1MOH      O    2   0.143   0.000   0.000
    1MOH      H    3   0.173   0.090   0.000
   1.0 1.0 1.0
"""


def blob(itp, gro):
    return base64.b64encode((itp + "\n=GRO=\n" + gro).encode()).decode()


def density(rundir):
    """g/cm3 of the prepared box, from the counts gmx was given."""
    masses = {"AR": 39.948, "HE": 4.0026, "SOL": 18.0154, "NA": 22.99, "CL": 35.453, "MOH": 32.042}
    mols = rt.molecules(os.path.join(rundir, "ecceSession.gmxtop"))
    edge = [float(x) for x in open(os.path.join(rundir, "ecceSession_prepare.gro")).read()
            .splitlines()[-1].split()[:3]]
    check(edge[0] == edge[1] == edge[2], "the box is a cube (%s)" % edge)
    grams = sum(masses[m] * n for m, n in mols.items()) / AVOGADRO
    return grams / (edge[0] * 1e-7) ** 3, mols, edge[0]


def refusals():
    def said(**keys):
        try:
            gmx_box.build(keys)
        except gmx_box.BoxError as e:
            return str(e)
        return ""
    for keys, words in (
            (dict(N1="0"), "whole number"), (dict(RHO="much"), "density"),
            (dict(RHO="nan"), "density"), (dict(ATOM1="AR 3.405 0.996 39.9"), "nm"),
            (dict(ATOM1="AR 0.34"), "needs a name"), (dict(KIND1="mol"), "Choose the topology"),
            (dict(KIND1="water", KIND2="water"), "same"), (dict(KIND2="lj", ATOM2="AR 0.3 1 40"), "same name"),
            (dict(KIND2="lj", AMOUNT="fraction", X2="0"), "empty"),
            (dict(KIND1="mol", MOL1=blob(METHANOL_ITP, METHANOL_GRO.replace("\n3\n", "\n2\n"))), "3 atoms"),
            (dict(KIND1="mol", MOL1=blob('#include "a.itp"\n', METHANOL_GRO)), "another file"),
            (dict(N1="1"), "more molecules")):
        check(words in said(**keys), "refused with a reason: %r" % said(**keys))


def arithmetic():
    species, edge, rho, top, _ = gmx_box.build(dict(N1="500", RHO="1.40"))
    want = (500 * 39.948 / AVOGADRO / 1.40) ** (1 / 3) * 1e7
    check(abs(edge - want) < 1e-4 and abs(rho - 1.4) < 1e-3, "500 Ar at 1.40 g/cm3: edge %.4f nm" % edge)
    species, _, _, _, _ = gmx_box.build(dict(KIND2="lj", AMOUNT="fraction", N1="400", X2="0.25"))
    check([(s["name"], s["n"]) for s in species] == [("AR", 300), ("HE", 100)], "a mole fraction of 0.25 in 400")
    _, _, _, top, _ = gmx_box.build(dict(KIND1="lj", KIND2="water"), ff="gromos54a7", water="spc")
    v, w = [float(x) for x in [l for l in top if l.startswith("LJ_AR")][0].split()[-2:]]
    check(abs((w / v) ** (1 / 6) - 0.3405) < 1e-5 and abs(v * v / 4 / w - 0.996) < 1e-4,
          "a GROMOS force field gets C6 and C12")
    for extra in (dict(), dict(KIND2="lj")):
        _, _, _, top, _ = gmx_box.build(dict(ATOM1="AR 0.5 1 39.948", **extra), ff="gromos54a7", water="spc")
        rule = top[top.index("[ defaults ]") + 1].split()[1]
        v, w = [float(x) for x in [l for l in top if l.startswith("LJ_AR")][0].split()[-2:]]
        check((rule, v, w) == ("2", 0.5, 1.0), "Lennard-Jones atoms alone: rule 2 with σ and ε, whatever the force field")
    for ff, water in (("amber99sb-ildn", "tip3p"), ("oplsaa", "tip4p"), ("charmm27", "tips3p")):
        atoms = gmx_box.water_atoms(water)
        check(abs(math.dist(atoms[0][1:], atoms[1][1:]) - 0.09572) < 1e-6, "water geometry of " + water)


def coordinates(gro):
    lines = open(gro).read().splitlines()
    return ([[float(l[20 + 8 * k:28 + 8 * k]) for k in range(3)] for l in lines[2:2 + int(lines[1])]],
            float(lines[-1].split()[0]))


def distance2(a, b, edge):
    return sum(((p - q + edge / 2) % edge - edge / 2) ** 2 for p, q in zip(a, b))


def liquid(first, last):
    """g(r) at its first peak, the fewest neighbours of an atom (a bubble's
    wall has few) and the mean square displacement (a solid has none)."""
    xyz, edge = coordinates(last)
    near = [0] * len(xyz)
    peak = 0
    for i, a in enumerate(xyz):
        for j in range(i):
            d2 = distance2(a, xyz[j], edge)
            peak += 2 * (0.36 ** 2 < d2 < 0.39 ** 2)
            if d2 < 0.54 ** 2:
                near[i] += 1
                near[j] += 1
    ideal = len(xyz) ** 2 / edge ** 3 * 4 / 3 * math.pi * (0.39 ** 3 - 0.36 ** 3)
    start, _ = coordinates(first)
    return peak / ideal, min(near), sum(distance2(a, b, edge) for a, b in zip(start, xyz)) / len(xyz)


def simulate(gmx, rundir, name, mdp, start):
    with open(os.path.join(rundir, name + ".mdp"), "w") as h:
        h.write(mdp)
    rc, out = run([gmx, "grompp", "-f", name + ".mdp", "-c", start, "-p", "topol.top", "-o", name + ".tpr"],
                  cwd=rundir)
    if check(rc == 0, "grompp accepts %s with no warning" % name):
        rc, out = run([gmx, "mdrun", "-deffnm", name, "-ntmpi", "1", "-ntomp", "4"], cwd=rundir)
        check(rc == 0, "mdrun finishes " + name)
    if rc:
        print(out[-1500:])
    return rc == 0


MINIMISE = "integrator = steep\nnsteps = 2000\nemtol = 100\nrvdw = 1.0\nrcoulomb = 1.0\n"
LIQUID = ("integrator = md\ndt = 0.002\nnsteps = 10000\ntcoupl = v-rescale\ntc-grps = System\ntau-t = 0.5\n"
          "ref-t = 94\ngen-vel = yes\ngen-temp = 94\ngen-seed = 7\nrvdw = 1.0\nrcoulomb = 1.0\n")


COLD = LIQUID.replace("ref-t = 94", "ref-t = 250").replace("gen-temp = 94", "gen-temp = 250") + \
    "coulombtype = PME\nconstraints = h-bonds\n"


def oxygen_shells(path):
    """g(r) of the oxygens at the first two distances of ice and between them."""
    lines = open(path).read().splitlines()
    box = [float(x) for x in lines[-1].split()[:3]]
    at = [[float(l[20 + 8 * i:28 + 8 * i]) for i in range(3)] for l in lines[2:-1] if l[10:15].strip() == "OW"]
    n = [0, 0, 0]
    shells = ((0.265, 0.290), (0.33, 0.37), (0.43, 0.47))
    for i, p in enumerate(at):
        for q in at[:i]:
            r = math.sqrt(sum((a - b - e * round((a - b) / e)) ** 2 for a, b, e in zip(p, q, box)))
            for k, (low, high) in enumerate(shells):
                n[k] += low < r < high
    rho = len(at) / (box[0] * box[1] * box[2])
    return [2 * m / len(at) / (4 / 3 * math.pi * (high ** 3 - low ** 3) * rho) for m, (low, high) in zip(n, shells)]


def quiet(rundir, name):
    log = open(os.path.join(rundir, name + ".log"), errors="replace").read()
    return "LINCS WARNING" not in log and "can not be settled" not in log


def crystals(gmx, make):
    d, log = make("ice", "WATER=tip4pice\nBOXKIND1=ice\nBOXCELLS=5 3 3\n")
    if d:
        check(rt.molecules(os.path.join(d, "ecceSession.gmxtop")) == {"SOL": 360} and "no net dipole" in log,
              "ice: 360 molecules")
        if simulate(gmx, d, "em", MINIMISE, "ecceSession_prepare.gro") and simulate(gmx, d, "cold", COLD, "em.gro"):
            first, gap, second = oxygen_shells(os.path.join(d, "cold.gro"))
            check(first > 3 and gap < 0.3 and second > 1.5 and quiet(d, "cold"),
                  "ice stays ice for 20 ps at 250 K: g(r) %.1f at 0.276 nm, %.2f at 0.35, %.1f at 0.45"
                  % (first, gap, second))

    d, log = make("ice-slab", "WATER=tip4pice\nBOXKIND1=ice\nBOXCELLS=5 3 3\nBOXVACUUM=5\n")
    if d:
        thick, box, low, high = slab(os.path.join(d, "ecceSession_prepare.gro"))
        check(abs(box[2] - 7.21) < 0.02 and abs(thick - 2.12) < 0.1 and abs(low + high - box[2]) < 0.1 and "constant volume" in log,
              "ice slab: %.2f nm thick in the middle of %.2f nm" % (thick, box[2]))
        if simulate(gmx, d, "em", MINIMISE, "ecceSession_prepare.gro") and \
                simulate(gmx, d, "cold", COLD, "em.gro"):
            thick, after, _, _ = slab(os.path.join(d, "cold.gro"))
            check(abs(thick - 2.15) < 0.12 and after == box and quiet(d, "cold"), "the slab holds for 20 ps: %.2f nm" % thick)

    d, log = make("water-slab", "WATER=spce\nBOXKIND1=water\nBOXN1=400\nBOXRHO=0.997\nBOXVACUUM=5\n")
    if d:
        thick, box, _, _ = slab(os.path.join(d, "ecceSession_prepare.gro"))
        check(abs(box[2] - 5 - box[0]) < 1e-3 and thick < box[0] + 0.3, "liquid slab: %.2f of %.2f nm" % (thick, box[2]))

    # by the radii of gmx solvate a water fits between eight ions
    d, log = make("salt-K", "WATER=spce\nPNAME=K\nBOXKIND1=crystal\nBOXCELLS=3 3 3\nBOXGAP=0.8\n")
    if d:
        mols = rt.molecules(os.path.join(d, "ecceSession.gmxtop"))
        there, within = waters_within(os.path.join(d, "ecceSession_prepare.gro"), 0.8)
        gone = int(log.split("removed from inside the crystal:")[1].split(".")[0])
        check(gone > 0 and within == 0 and there == mols["SOL"], "KCl in water: %d waters inside removed, %d left, %s"
              % (gone, within, mols))
        if simulate(gmx, d, "em", MINIMISE, "ecceSession_prepare.gro"):
            _, within = waters_within(os.path.join(d, "em.gro"), 0.9)
            check(within == 0, "KCl in water: %d inside after minimisation" % within)

    d, log = make("salt", "WATER=tip4pice\nBOXKIND1=crystal\nBOXCELLS=2 2 2\nBOXGAP=0.8\n")
    if d:
        there, within = waters_within(os.path.join(d, "ecceSession_prepare.gro"), 0.8)
        check(within == 0 and "removed from inside the crystal:" in log, "NaCl in water: %d inside" % within)
        mols = rt.molecules(os.path.join(d, "ecceSession.gmxtop"))
        # 33.4 molecules per nm3 of the space the crystal leaves
        room = (2 * 0.564 + 1.6) ** 3 - (2 * 0.564) ** 3
        check(mols["NA"] == mols["CL"] == 32 and 0.85 < mols["SOL"] / room / 33.4 < 1.05 and "total charge 0" in log,
              "NaCl in water: %s" % mols)
        warm = COLD.replace("250", "300")
        if simulate(gmx, d, "em", MINIMISE, "ecceSession_prepare.gro") and simulate(gmx, d, "warm", warm, "em.gro"):
            check(quiet(d, "warm"), "NaCl in water runs for 20 ps")


def waters_within(path, gap):
    """The waters, and those with O more than gap from every wall."""
    lines = open(path).read().splitlines()
    box = [float(v) for v in lines[-1].split()[:3]]
    at = [[float(l[20 + 8 * i:28 + 8 * i]) for i in range(3)] for l in lines[2:-1] if l[10:15].strip() == "OW"]
    return len(at), sum(all(gap < v < e - gap for v, e in zip(p, box)) for p in at)


def slab(path):
    """How thick a slab is along z between the points of half the density inside,
    the box, and the lowest and highest oxygen.  The distance between those two
    is no thickness: one molecule on top of the surface adds 0.3 nm to it.  The
    density is a mean over 0.37 nm, one layer of ice."""
    lines = open(path).read().splitlines()
    z = [float(l[36:44]) for l in lines[2:-1] if l[10:15].strip() == "OW"]
    low, high, middle = min(z), max(z), sum(z) / len(z)

    def near(x):
        return sum(abs(v - x) < 0.185 for v in z)
    inside = sum(near(middle + 0.02 * i) for i in range(-20, 21)) / 41
    dense = [x for x in (low - 0.4 + 0.01 * i for i in range(int((high - low + 0.8) / 0.01))) if near(x) > inside / 2]
    return max(dense) - min(dense), [float(v) for v in lines[-1].split()[:3]], low, high


def boxes(gmx, tmp):
    home = rt.Home(tmp, gmx)
    dummy = os.path.join(tmp, "none.pdb")
    open(dummy, "w").close()

    def make(name, recipe):
        d = rt.prepare(gmx, home, tmp, name, "SOURCE=box\n" + recipe, dummy)
        log = open(os.path.join(tmp, "run-prep-" + name, "gromacs.gmxlog"), errors="replace").read()
        if d is None:
            print(log[-1200:])
        check("gmx insert-molecules" not in log, name + ": packed at launch, no insert-molecules in the job")
        return d, log

    d, log = make("argon", "BOXN1=500\nBOXRHO=1.40\n")
    if d:
        rho, mols, edge = density(d)
        check(abs(rho / 1.40 - 1) < 0.02 and mols == {"AR": 500}, "argon: %.3f g/cm3, %s" % (rho, mols))
        check(abs(edge - 2.872) < 0.001 and "ECCE-PREPARE done" in log, "argon: edge %.3f nm" % edge)
        start = "ecceSession_prepare.gro"
        if simulate(gmx, d, "em", MINIMISE, start) and simulate(gmx, d, "liquid", LIQUID, "em.gro"):
            g, fewest, msd = liquid(os.path.join(d, "em.gro"), os.path.join(d, "liquid.gro"))
            check(g > 2 and fewest >= 7 and msd > 0.05,
                  "argon stays a liquid for 20 ps: g(r) peak %.1f, at least %d neighbours, moved %.2f nm2"
                  % (g, fewest, msd))

    d, log = make("brine", "FF=amber99sb-ildn\nWATER=spce\nBOXKIND1=water\nBOXN1=900\nBOXKIND2=salt\n"
                  "BOXN2=16\nBOXRHO=1.03\n")
    if d:
        rho, mols, edge = density(d)
        check(abs(rho / 1.03 - 1) < 0.02 and mols == {"SOL": 900, "NA": 16, "CL": 16},
              "NaCl in water: %.3f g/cm3, %s" % (rho, mols))
        check("total charge 0" in log and "waters=900 pos=16 neg=16" in log, "NaCl in water: neutral, counted")
        simulate(gmx, d, "em", MINIMISE, "ecceSession_prepare.gro")

    for ff, water in (("oplsaa", "tip4p"), ("charmm27", "tip3p"), ("gromos54a7", "spc"),
                      ("amber99sb-ildn", "tip5p")):
        d, log = make("water-" + ff, "FF=%s\nWATER=%s\nBOXKIND1=water\nBOXN1=400\nBOXRHO=0.997\n"
                      "BOXKIND2=lj\nBOXN2=4\n" % (ff, water))
        if d:
            _, mols, _ = density(d)
            check(mols == {"SOL": 400, "HE": 4}, "%s with %s: %s" % (ff, water, mols))

    d, log = make("methanol", "WATER=spce\nBOXKIND1=water\nBOXAMOUNT=fraction\nBOXN1=500\nBOXX2=0.2\n"
                  "BOXKIND2=mol\nBOXRHO=0.94\nBOXMOL2=%s\n"
                  % blob(METHANOL_ITP.replace("C 1 0.265", "C 1 0.265 15.035"), METHANOL_GRO))
    if d:
        rho, mols, _ = density(d)
        check(abs(rho / 0.94 - 1) < 0.02 and mols == {"SOL": 400, "MOH": 100},
              "a molecule from its own files: %.3f g/cm3, %s" % (rho, mols))
        simulate(gmx, d, "em", MINIMISE, "ecceSession_prepare.gro")

    # packed at launch (#1548): what fits is packed, Launch warns, the job runs
    d, log = make("dense", "BOXN1=300\nBOXRHO=14\n")
    if d:
        mols = rt.molecules(os.path.join(d, "ecceSession.gmxtop"))
        check(0 < mols.get("AR", 0) < 300 and "WARNING: Only %d of the 300 AR" % mols["AR"] in log,
              "a density that cannot be reached: %s packed, and the output says so" % mols)
    crystals(gmx, make)


def main():
    rt.verbose = "-v" in sys.argv
    arithmetic()
    refusals()
    gmx = None if "--no-gmx" in sys.argv else rt.find_gmx()
    if gmx is None:
        print("no gmx: no box was packed")
    else:
        base = os.path.expanduser("~/.cache")
        os.makedirs(base, exist_ok=True)
        tmp = tempfile.mkdtemp(prefix="gmx-box-", dir=base)
        try:
            boxes(gmx, tmp)
        finally:
            if "--keep" in sys.argv:
                print("kept", tmp)
            else:
                shutil.rmtree(tmp, ignore_errors=True)
    print("%d failure(s)" % len(rt.failures))
    return 1 if rt.failures else (77 if gmx is None else 0)


if __name__ == "__main__":
    sys.exit(main())
