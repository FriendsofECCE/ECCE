#!/usr/bin/env python3
"""The crystals of GROMACS Prepare's box of molecules (#543), without GROMACS.

Everything is measured on the coordinates and the topology the job gets: each
hydrogen bond of ice holds one hydrogen, the water is the model's, the dipole
is zero, TIP4P/Ice's virtual site lies where its atom list has it; NaCl keeps
its lattice and its margin of water; a vacuum is announced with its warnings.

    tests/gromacs_md/crystal_test.py
"""

import math
import os
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "scripts", "parsers"))

import gmx_box  # noqa: E402
import gmx_check  # noqa: E402
import gmx_crystal  # noqa: E402

failures = 0


def check(ok, what):
    global failures
    if not ok:
        failures += 1
        print("FAIL: " + what)
    return ok


def built(water="tip4pice", ff="amber99sb-ildn", **keys):
    """The summary, the .gro lines, the topology, and the other recipe lines."""
    lines = gmx_box.recipe(*gmx_box.build(keys, ff=ff, water=water))
    said = [l[5:] for l in lines if l.startswith("NOTE=")][0]
    return (said, [l[6:] for l in lines if l.startswith("GRO=0 ")], [l[4:] for l in lines if l.startswith("TOP=")],
            [l for l in lines if not l.startswith(("NOTE=", "GRO=", "TOP="))])


def atoms(gro):
    check(len(gro) == int(gro[1]) + 3, "the .gro counts its atoms")
    return ([(l[5:10].strip(), l[10:15].strip(), [float(l[20 + 8 * i:28 + 8 * i]) for i in range(3)])
             for l in gro[2:-1]], [float(v) for v in gro[-1].split()])


def apart(p, q, box):
    d = [(b - a) - e * round((b - a) / e) for a, b, e in zip(p, q, box)]
    return math.sqrt(sum(v * v for v in d))


def ice(cells, water, charges):
    said, gro, _, other = built(water, KIND1="ice", CELLS=cells)
    at, box = atoms(gro)
    name = "ice %s, %s: " % (cells, water)
    sites = len(charges)
    n = len(at) // sites
    a, b, c = [int(v) for v in cells.split()]
    check(n == 8 * a * b * c and "PLACED=SOL %d" % n in other and "SOLVATE=0" in other, name + "%d molecules" % n)
    rho = n * 18.0154 / 602.214 / (box[0] * box[1] * box[2])
    check(abs(rho - 0.92) < 0.001, name + "%.4f g/cm3" % rho)
    oxygens = [at[i * sites][2] for i in range(n)]
    hydrogens = [[at[i * sites + j][2] for j in (1, 2)] for i in range(n)]
    bonds, wrong = 0, 0
    for i in range(n):
        near = [j for j in range(n) if j != i and apart(oxygens[i], oxygens[j], box) < 0.32]
        if len(near) != 4 or any(abs(apart(oxygens[i], oxygens[j], box) - 0.2765) > 0.002 for j in near):
            wrong += 1
        for j in near:
            if j > i:
                bonds += 1
                held = sum(apart(h, oxygens[j], box) < 0.2 for h in hydrogens[i]) + \
                    sum(apart(h, oxygens[i], box) < 0.2 for h in hydrogens[j])
                wrong += held != 1
    check(bonds == 2 * n and wrong == 0, name + "four neighbours at 0.276 nm and one H per bond (%d wrong)" % wrong)
    # Along the bonds the .gro's rounding cancels: every oxygen is two starts and two ends.
    total = [0, 0, 0]
    for i in range(n):
        for h in hydrogens[i]:
            to = min((j for j in range(n) if j != i), key=lambda j: apart(h, oxygens[j], box))
            total = [t + d - e * round(d / e) for t, d, e in
                     zip(total, [q - p for p, q in zip(oxygens[i], oxygens[to])], box)]
    check(math.dist(total, (0, 0, 0)) < 0.001 and "no net dipole" in said, name + "net dipole %s nm of bonds" % total)
    dipole = [sum(q * at[i * sites + j][2][k] for i in range(n) for j, q in enumerate(charges)) for k in range(3)]
    check(math.dist(dipole, (0, 0, 0)) < 0.1, name + "net dipole of %.3f e nm" % math.dist(dipole, (0, 0, 0)))
    return at, hydrogens, oxygens


at, h, o = ice("3 2 2", "tip4pice", (0, 0.5897, 0.5897, -1.1794))
# the disorder: the H atoms do not repeat from one cell to the next
turns = {tuple(round(p - q, 2) for pair in h[i:i + 1] for hh in pair for p, q in zip(hh, o[i])) for i in range(0, len(o), 8)}
check(len(turns) > 3, "the protons are disordered (%d orientations of the first molecule)" % len(turns))
ice("5 4 4", "spce", (-0.8476, 0.4238, 0.4238))
ice("4 3 3", "tip4p", (0, 0.52, 0.52, -1.04))
ice("4 3 3", "tip5p", (0, 0.241, 0.241, -0.241, -0.241))
check("made for ice" in built("spce", KIND1="ice", CELLS="2 2 2")[0], "another water model for ice is remarked on")

# Hexagonal, not cubic: along c the bonds of the two oxygens are eclipsed (dihedrals
# 0 and 120), within a layer staggered (60 and 180).  Cubic ice has only the second.
box, waters, _ = gmx_crystal.ice((3, 2, 2), 0.92, 18.0154)
o = [w[0] for w in waters]


def bond(p, q):
    return [(b - a) - e * round((b - a) / e) for a, b, e in zip(p, q, box)]


def across(u, axis):
    share = sum(x * y for x, y in zip(u, axis)) / sum(x * x for x in axis)
    return [x - share * y for x, y in zip(u, axis)]


seen = {True: set(), False: set()}
arms = [[(j, bond(p, q)) for j, q in enumerate(o) if q is not p and math.hypot(*bond(p, q)) < 0.32] for p in o]
for i in range(len(o)):
    for j, axis in arms[i]:
        for u in [across(v, axis) for k, v in arms[i] if k != j]:
            for w in [across(v, axis) for k, v in arms[j] if k != i]:
                cos = sum(x * y for x, y in zip(u, w)) / math.hypot(*u) / math.hypot(*w)
                seen[abs(axis[2]) > 0.2].add(round(math.degrees(math.acos(max(-1, min(1, cos))))))
check(seen == {True: {0, 120}, False: {60, 180}}, "the layers of ice are stacked ABAB: %s" % seen)
orders = {str([[round(x, 2) for x in w[1] + w[2]] for w in gmx_crystal.ice((3, 2, 2), 0.92, 18.0154, seed)[1]]) for seed in (1, 2, 3)}
check(len(orders) == 3, "another seed, another order of the protons")

# The topology's virtual site against the site the coordinates have.
for ff, want in (("amber99sb-ildn", (0.31668, 0.88216)), ("gromos54a7", None)):
    top = built(ff=ff, KIND1="ice", CELLS="2 2 2")[2]
    v, w = [float(x) for x in [l for l in top if l.startswith("OW_ice")][0].split()[-2:]]
    if want is None:
        v, w = (w / v) ** (1 / 6), v * v / 4 / w
    check(abs(v - 0.31668) < 1e-5 and abs(w - 0.88216) < 1e-4, "TIP4P/Ice with %s: %g nm, %g kJ/mol" % (ff, v, w))
    share = float(top[top.index("[ virtual_sites3 ]") + 1].split()[-1])
    oh, hh = [float(x) for x in top[top.index("[ settles ]") + 1].split()[-2:]]
    frame = [p[1:] for p in gmx_box.water_atoms("tip4pice")]
    check(abs(math.dist(frame[0], frame[1]) - oh) < 1e-5 and abs(math.dist(frame[1], frame[2]) - hh) < 1e-5,
          "the constraints are the model's geometry")
    site = [share * (frame[1][k] + frame[2][k]) for k in range(3)]
    check(math.dist(site, frame[3]) < 1e-4 and abs(math.dist(site, frame[0]) - 0.01577) < 1e-5,
          "the charge site is 0.01577 nm from the oxygen")
    check(abs(sum(float(l.split()[6]) for l in top if " SOL " in l)) < 1e-9, "the molecule is neutral")

# NaCl in water
said, gro, top, other = built(KIND1="crystal", CELLS="3 2 2", GAP="1.2")
at, box = atoms(gro)
check(len(at) == 96 and math.dist(box, (4.092, 3.528, 3.528)) < 1e-4, "NaCl: 96 ions, box %s" % box)
check("PLACED=NA 48" in other and "PLACED=CL 48" in other and "SOLVATE=1" in other, "NaCl: counts for the job")
low, high = min(p[2][0] for p in at), max(p[2][0] for p in at)
check(abs(low - 1.2 - 0.141) < 0.002 and abs(box[0] - high - 1.2 - 0.141) < 0.002, "NaCl: water margin on both sides")
inner = [p for p in at if all(1.2 + 0.25 < x < e - 1.2 - 0.25 for x, e in zip(p[2], box))]
for p in inner:
    near = [q[1] for q in at if 0.01 < math.dist(p[2], q[2]) < 0.3]
    check(near == ["CL" if p[1] == "NA" else "NA"] * 6, "NaCl: six neighbours of the other kind")
check(inner and "about" in said and "OW_ice" in "\n".join(top), "NaCl: the water is estimated, its model in the topology")
said, gro, _, other = built("spce", KIND1="crystal", CELLS="4 4 4", GAP="0")
at, box = atoms(gro)
check("SOLVATE=0" in other and abs(box[0] - 4 * 0.564) < 1e-6 and "2.1" in said, "NaCl without water: %s" % said)
check(all(abs(apart(p[2], at[0][2], box) - 0.282) > 0.003 or p[1] == "CL" for p in at), "NaCl: periodic")

# A vacuum, for a crystal and for a liquid
said, _, _, other = built(KIND1="ice", VACUUM="3")
check("VACUUM=3" in other and "constant volume" in said and "twice" in said, "a thin vacuum: " + said)
said, _, _, other = built(KIND1="water", N1="900", RHO="1.0", VACUUM="9")
check("VACUUM=9" in other and "SOLVATE=1" not in other and "constant volume" in said and "twice" not in said, "a liquid slab: " + said)
check("vacuum" not in built(KIND1="water", N1="900", RHO="1.0")[0], "no vacuum, no remark")



# The later runs of a slab: gmx_check speaks of the three settings, and only then
class Frame:
    def __init__(self, gro, vacuum):
        at, box = atoms(gro)
        self.xyz = [[p[2][0], p[2][1], p[2][2] + vacuum / 2] for p in at]
        self.box = [[box[0], 0, 0], [0, box[1], 0], [0, 0, box[2] + vacuum]]


ice_gro = built(KIND1="ice", CELLS="5 3 3")[1]
bad = {"integrator": "md", "pcoupl": "C-rescale", "dispcorr": "EnerPres", "coulombtype": "PME"}
good = {"integrator": "md", "coulombtype": "PME"}
text = " ".join(w for w, _ in gmx_check.slab_checks(bad, Frame(ice_gro, 3)))
check(all(w in text for w in ("closes the vacuum", "same density", "twice")), "a slab, three settings: " + text)
check(not any(grave for _, grave in gmx_check.slab_checks(bad, Frame(ice_gro, 3))), "a slab: said, not forbidden")
check(gmx_check.slab_checks(good, Frame(ice_gro, 5)) == [], "a slab with the settings it needs")
check(gmx_check.slab_checks(bad, Frame(ice_gro, 0)) == [], "bulk ice is not a slab")

# A slab Prepare made is known by what it stored, however thin the vacuum
with tempfile.TemporaryDirectory(dir=HERE) as work:
    for vacuum, thin in (("0.5", True), ("1.5", True), ("4", True), ("4.4", False), ("0", None)):
        _, gro, top, _ = built(KIND1="ice", CELLS="5 3 3", VACUUM=vacuum)
        with open(os.path.join(work, "topol.top"), "w") as f:
            f.write("; ECCE-RUN x\n" + "\n".join(top) + "\n")
        frame = Frame(gro, float(vacuum))
        with open(os.path.join(work, "conf.gro"), "w") as f:
            f.write("\n".join(gro[:2] + [l[:20] + "%8.3f%8.3f%8.3f" % tuple(x) for l, x in zip(gro[2:-1], frame.xyz)] +
                              ["%10.5f%10.5f%10.5f" % tuple(frame.box[i][i] for i in range(3))]) + "\n")
        with open(os.path.join(work, "run.mdp"), "w") as f:
            f.write("integrator = md\npcoupl = C-rescale\nDispCorr = EnerPres\ncoulombtype = PME\nrvdw = 0.9\nrcoulomb = 0.9\n")
        text = " ".join(w for w, _ in gmx_check.check(work, "run.mdp"))
        check(all((w in text) == (thin is not None) for w in ("closes the vacuum", "same density")) and
              ("twice the thickness" in text) == bool(thin), "ice with %s nm of vacuum: %s" % (vacuum, text))
drop = Frame(built("spce", KIND1="crystal", CELLS="2 2 2", GAP="2")[1], 0)
check(gmx_check.slab_checks(bad, drop) == [], "a cluster with empty space all round is not a slab")

for keys, words in ((dict(CELLS="3 3"), "three whole"), (dict(CELLS="0 3 3"), "three whole"), (dict(CELLS="90 90 90"), "most"),
                    (dict(VACUUM="-1"), "number"), (dict(KIND1="crystal", GAP="x"), "thickness"),
                    (dict(KIND1="crystal", CELLS="1 1 999", GAP="0", VACUUM="500"), "1063 nm long with the vacuum"),
                    (dict(KIND1="lj", SIZEBY="edge", EDGE="600", VACUUM="500"), "1100 nm long with the vacuum"),
                    (dict(KIND1="lj", SIZEBY="edge", EDGE="999.5"), "999 nm is the most"),
                    (dict(KIND1="water", KIND2="ice"), "as the first")):
    try:
        gmx_box.build(dict(dict(KIND1="ice"), **keys))
        check(False, "refused: %s" % keys)
    except gmx_box.BoxError as e:
        check(words in str(e), "refused with a reason: %s" % e)

print("%d failure(s)" % failures)
sys.exit(1 if failures else 0)
