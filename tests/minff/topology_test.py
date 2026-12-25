#!/usr/bin/env python3
"""Bonds and angles that minff_topology.py writes, checked on their own terms and
not against atomipy: they are the ones found by looking at every periodic image,
and their number per cell does not depend on the order of the atoms, on the
choice of the cell's axes, or on the cell an atom is written in."""
import contextlib
import glob
import io
import math
import os
import random
import sys
import tempfile
from collections import Counter

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(ROOT, "scripts"))
import ecce_minerals      # noqa: E402
import minff_topology as mt      # noqa: E402

CELLS = os.path.join(ROOT, "third_party", "minff", "unit_cells")
fails = 0


def check(ok, what):
    global fails
    print(("ok    " if ok else "FAIL  ") + what)
    fails += not ok


def cell(part):
    """([(element, (x, y, z))], box of 9 numbers) in Angstrom."""
    path = [p for p in sorted(glob.glob(os.path.join(CELLS, "*.pdb")))
            if os.path.basename(p).startswith(part)][0]
    atoms, box = ecce_minerals.import_structure(path)
    ecce_minerals.set_elements(atoms)
    box = ecce_minerals._normalize(box)[0]
    return ([(a["element"], (a["x"], a["y"], a["z"])) for a in atoms],
            list(box) + [0.0] * (9 - len(box)))


def images(p, q, box, limit):
    """Vectors from p to every image of q within limit.  The third lattice vector
    alone sets z, then the second y, so no image can be missed."""
    lx, ly, lz, xy, xz, yz = box[0], box[1], box[2], box[5], box[7], box[8]
    x, y, z = (b - a for a, b in zip(p, q))
    for k in range(math.ceil((-limit - z) / lz), math.floor((limit - z) / lz) + 1):
        w, v, u = z + k * lz, y + k * yz, x + k * xz
        for j in range(math.ceil((-limit - v) / ly), math.floor((limit - v) / ly) + 1):
            s, t = v + j * ly, u + j * xy
            for i in range(math.ceil((-limit - t) / lx), math.floor((limit - t) / lx) + 1):
                if (t + i * lx) ** 2 + s * s + w * w <= limit * limit:
                    yield t + i * lx, s, w


def expected(atoms, box):
    """(O-H bonds, angles) as counted lists of atom numbers from 1."""
    near = [[] for _ in atoms]
    for i, (e, p) in enumerate(atoms):
        for j, (g, q) in enumerate(atoms):
            if e != g:
                near[i] += [j] * len(list(images(p, q, box, 1.2 if "H" in (e, g) else 2.45)))
    bonds = Counter((i + 1, j + 1) for i, n in enumerate(near) for j in n
                    if i < j and "H" in (atoms[i][0], atoms[j][0]))
    angles = Counter((min(a, b) + 1, i + 1, max(a, b) + 1) for i, n in enumerate(near)
                     for m, a in enumerate(n) for b in n[m + 1:])
    return bonds, angles


def written(atoms, box, *options):
    """(bonds, angles, atom types) of min.itp, or the refusal."""
    with tempfile.TemporaryDirectory() as tmp:
        path, out, said = os.path.join(tmp, "in.gro"), os.path.join(tmp, "out"), io.StringIO()
        with open(path, "w") as f:
            f.write("test\n%d\n" % len(atoms))
            for i, (e, p) in enumerate(atoms, 1):
                f.write("%5d%-5s%5s%5d%8.3f%8.3f%8.3f\n" % ((1, "MIN", e, i) + tuple(v / 10 for v in p)))
            f.write("".join("%10.5f" % (v / 10) for v in box) + "\n")
        with contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(said):
            code = mt.main(["build", path, "-o", out] + list(options))
        if code:
            return said.getvalue()
        bonds, angles, types, section, used = Counter(), Counter(), Counter(), "", []
        with open(os.path.join(out, "min.itp"), encoding="utf-8") as f:
            for line in f:
                w = line.split(";")[0].split()
                if line.startswith("#ifdef"):       # as GROMACS reads it with one -D
                    used.append(line.split()[1] == "CLAYFF_MOH_2004")
                elif line.startswith("#else"):
                    used[-1] = not used[-1]
                elif line.startswith("#endif"):
                    used.pop()
                elif not all(used):
                    continue
                elif line.startswith("["):
                    section = line.strip("[] \n")
                elif w and section == "atoms":
                    types[w[1]] += 1
                elif w and section == "bonds":
                    bonds[tuple(sorted(map(int, w[:2])))] += 1
                elif w and section == "angles":
                    i, j, k = map(int, w[:3])
                    angles[min(i, k), j, max(i, k)] += 1
        return bonds, angles, types


def sound(atoms, box, name):
    """Checks both force fields; returns what must be the same in every setting."""
    bonds, angles = expected(atoms, box)
    got, clay = written(atoms, box), written(atoms, box, "--forcefield", "clayff")
    if isinstance(got, str) or isinstance(clay, str):
        check(False, name + ": " + str(got)[-200:])
        return None
    pairs = {(a, i) for a, i, b in angles} | {(b, i) for a, i, b in angles}
    stray = [t for t in got[1] if (t[0], t[1]) not in pairs or (t[2], t[1]) not in pairs]
    check(not stray, "%s: the outer atoms of every angle are bonded to its middle atom%s"
          % (name, " (%d are not, first %d-%d-%d)" % ((len(stray),) + stray[0]) if stray else ""))
    check(got[1] == angles, "%s: angles, %d written, %d there are"
          % (name, sum(got[1].values()), sum(angles.values())))
    check(got[0] == bonds == clay[0], "%s: O-H bonds, %d (ClayFF %d) written, %d there are"
          % (name, sum(got[0].values()), sum(clay[0].values()), sum(bonds.values())))
    hydroxyl = Counter({t: n for t, n in angles.items()
                        if [atoms[t[0] - 1][0], atoms[t[2] - 1][0]].count("H") == 1})
    check(clay[1] == hydroxyl, "%s: ClayFF's M-O-H angles, %d written, %d there are"
          % (name, sum(clay[1].values()), sum(hydroxyl.values())))
    return sum(got[0].values()), sum(got[1].values()), got[2], clay[2]


def same(results, name):
    first = next(iter(results.values()))
    other = [n for n, r in results.items() if r != first]
    check(first is not None and not other, "%s: the same numbers of bonds, angles and types in every setting%s"
          % (name, " (not: %s)" % ", ".join(other) if other else ""))


def muscovite():
    """Muscovite 2M1, C2/c, with its potassium."""
    sites = (("K", 0, .0980, .25), ("Al", .2502, .0835, 0), ("Si", .4646, .9291, .1355),
             ("Si", .4516, .2583, .1355), ("O", .4174, .0927, .1683), ("O", .2513, .8105, .1580),
             ("O", .2505, .3707, .1688), ("O", .4614, .9436, .0534), ("O", .3859, .2517, .0535),
             ("O", .4566, .5627, .0502), ("H", .3730, .6500, .0610))
    box = ecce_minerals._normalize([5.1918, 9.0153, 20.0457, 90.0, 95.735, 90.0])[0]
    atoms = []
    for e, x, y, z in sites:
        seen = set()
        for u, v, w in ((x, y, z), (-x, y, .5 - z), (-x, -y, -z), (x, -y, .5 + z)):
            for h in (0, .5):
                seen.add(tuple(round(t % 1, 5) % 1 for t in (u + h, v + h, w)))
        atoms += [(e, (box[0] * u + box[7] * w, box[1] * v, box[2] * w)) for u, v, w in sorted(seen)]
    return atoms, box


# The order of the atoms: also with an atom first that is bonded to nothing (K).
for part, orders in (("Muscovite", ("K", "O", "H", "Al", "Si")), ("Kaolinite", ("Al", "H")),
                     ("Brucite", ("Mg", "H"))):
    atoms, box = muscovite() if part == "Muscovite" else cell(part)
    seen = {}
    for e in orders:
        seen[e + " first"] = sound(sorted(atoms, key=lambda a: a[0] != e), box, "%s, %s first" % (part, e))
    mixed = list(atoms)
    random.Random(1).shuffle(mixed)
    seen["mixed"] = sound(mixed, box, part + ", mixed order")
    same(seen, part + ", order")

# An atom that is only the middle of angles comes first (atom number 0 was written).
atoms = [("Si", (5.0, 5.0, 5.0))] + [("O", (5.0 + x, 5.0 + y, 5.0 + z)) for x, y, z in
                                     ((.93, .93, .93), (-.93, -.93, .93), (-.93, .93, -.93), (.93, -.93, -.93))]
sound(atoms, [12.0] * 3 + [0.0] * 6, "SiO4, Si first")

# The same crystal with other axes, some very oblique.
for part in ("Brucite", "Kaolinite", "Periclase", "Muscovite"):
    atoms, box = muscovite() if part == "Muscovite" else cell(part)
    seen = {}
    for name, p, q, s in (("as it is", 0, 0, 0), ("b - a", -1, 0, 0), ("b + a", 1, 0, 0), ("b + 2a", 2, 0, 0),
                          ("c + a", 0, 1, 0), ("c - 2a", 0, -2, 0), ("c + a + b", 0, 1, 1)):
        turned = list(box)
        turned[5] += p * box[0]
        turned[7] += q * box[0] + s * box[5]
        turned[8] += s * box[1]
        seen[name] = sound(atoms, turned, "%s, %s" % (part, name))
    same(seen, part + ", axes")

# Atoms written several cells away.
atoms, box = cell("Periclase")
big, wide = ecce_minerals.replicate([dict(type=e, x=p[0], y=p[1], z=p[2]) for e, p in atoms], box, [2, 2, 2])
wide = list(ecce_minerals._normalize(wide)[0])
far = [(a["type"], (a["x"] + wide[0] * (i % 5 - 2), a["y"], a["z"] - wide[2] * (i % 3)))
       for i, a in enumerate(big)]
near = [(a["type"], (a["x"], a["y"], a["z"])) for a in big]
wide += [0.0] * (9 - len(wide))
same({"near": sound(near, wide, "Periclase 2x2x2"), "far": sound(far, wide, "Periclase 2x2x2, atoms in other cells")},
     "Periclase, atoms in other cells")

print("%d failed" % fails if fails else "PASS")
sys.exit(1 if fails else 0)
