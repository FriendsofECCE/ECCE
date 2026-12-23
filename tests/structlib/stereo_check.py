#!/usr/bin/env python3
"""Stereochemistry of the named Structure Library molecules (no build, no network).

    tests/structlib/stereo_check.py [library-dir]

The standard InChI made by Open Babel from each file's coordinates and bond
orders must equal the one in stereo_expected.tsv (PubChem, by name; the third
column says so where another source was needed).  The amino acids, nucleotides
and nucleic acid units are checked by the sign of their centres instead.
Exit 1 on failure, 77 (skipped) without obabel.
"""
import glob
import os
import re
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
LIB = sys.argv[1] if len(sys.argv) > 1 else os.path.join(
    HERE, "..", "..", "data", "client", "StructureLibrary")


def read(path):
    """[(symbol, (x, y, z))], [(i, j, order)] from 0, without Nub pseudo-atoms."""
    atoms, bonds, part = [], [], ""
    with open(path, encoding="latin-1") as f:
        for line in f:
            if line.startswith("#"):
                continue
            if ":" in line:
                part = line.split(":")[0].strip()
                continue
            w = line.split()
            if part == "atom_list" and len(w) > 3:
                atoms.append((w[0].rstrip("+-"), tuple(map(float, w[1:4]))))
            elif part == "bond_list" and len(w) > 1:
                bonds.append((int(w[0]) - 1, int(w[1]) - 1,
                              round(float(w[2])) if len(w) > 2 else 1))
    return atoms, bonds


def molblock(atoms, bonds):
    """V2000 block; the file has no charges, so four-valent N is written as N+
    (a nitro oxygen as O-). Other open valences get their H from Open Babel."""
    total = [0] * len(atoms)
    for i, j, k in bonds:
        total[i] += k
        total[j] += k
    charge = {i: 1 for i, a in enumerate(atoms) if a[0] == "N" and total[i] == 4}
    for i, j, k in bonds:
        for n, o in ((i, j), (j, i)):
            if n in charge and atoms[o][0] == "O" and total[o] == 1:
                charge[o] = -1
    out = ["", " ecce".ljust(20) + "3D", "",
           "%3d%3d  0  0  0  0  0  0  0  0999 V2000" % (len(atoms), len(bonds))]
    out += ["%10.4f%10.4f%10.4f %-3s 0  0  0  0  0" % (a[1] + (a[0],)) for a in atoms]
    out += ["%3d%3d%3d  0" % (i + 1, j + 1, k) for i, j, k in bonds]
    out += ["M  CHG  1%4d%4d" % (i + 1, q) for i, q in sorted(charge.items())]
    return "\n".join(out + ["M  END", ""])


def inchi_of(atoms, bonds):
    r = subprocess.run(["obabel", "-imol", "-oinchi"], input=molblock(atoms, bonds),
                       capture_output=True, text=True)
    return r.stdout.strip()


def inchi(path):
    return inchi_of(*read(path))


def layers(text):
    """(constitution, stereo) of an InChI."""
    parts = text.split("/")[1:]
    return ("/".join(p for p in parts if p[0] not in "btmspq"),
            "/".join(p for p in parts if p[0] in "btms"))


def expected():
    out = {}
    with open(os.path.join(HERE, "stereo_expected.tsv"), encoding="utf-8") as f:
        for line in f:
            if line.strip() and not line.startswith("#"):
                name, text = line.rstrip("\n").split("\t")[:2]
                out[name] = text
    return out


class Graph:
    def __init__(self, atoms, bonds):
        self.sym = [a[0] for a in atoms]
        self.pos = [a[1] for a in atoms]
        self.nbr = [dict() for _ in atoms]
        for i, j, k in bonds:
            self.nbr[i][j] = k
            self.nbr[j][i] = k

    def near(self, i, sym):
        return [j for j in self.nbr[i] if self.sym[j] == sym]

    def sign(self, centre, a, b, c):
        """+1 or -1: the sense of a, b, c around the centre; 0 when nearly flat."""
        x, y, z = [[p - q for p, q in zip(self.pos[k], self.pos[centre])] for k in (a, b, c)]
        v = (x[0] * (y[1] * z[2] - y[2] * z[1]) - x[1] * (y[0] * z[2] - y[2] * z[0])
             + x[2] * (y[0] * z[1] - y[1] * z[0]))
        return 0 if abs(v) < 1.0 else (1 if v > 0 else -1)


def residue_centres(g):
    """[(name, sign)] of the C-alpha, and of the C-beta of Ile and Thr; + is L."""
    out = []
    for a in range(len(g.sym)):
        if g.sym[a] != "C" or not g.near(a, "N"):
            continue
        acyl = [c for c in g.near(a, "C")
                if any(len(g.nbr[o]) == 1 for o in g.near(c, "O"))]
        side = [c for c in g.near(a, "C") if c not in acyl]
        if len(acyl) != 1 or len(side) != 1:
            continue
        b = side[0]
        out.append(("C-alpha", g.sign(a, g.near(a, "N")[0], acyl[0], b)))
        rest = [c for c in g.near(b, "C") if c != a]
        if g.near(b, "O") and len(rest) == 1:
            out.append(("C-beta", g.sign(b, a, g.near(b, "O")[0], rest[0]) * THR))
        elif len(rest) == 2 and len(g.near(rest[0], "C")) != len(g.near(rest[1], "C")):
            rest.sort(key=lambda c: -len(g.near(c, "C")))
            out.append(("C-beta", g.sign(b, a, rest[0], rest[1]) * ILE))
    return out


def sugar_centres(g):
    """[(name, sign)] of C1' to C4' of every (deoxy)ribose; + is beta-D."""
    out = []
    for c1 in range(len(g.sym)):
        if g.sym[c1] != "C" or len(g.near(c1, "N")) != 1 or len(g.near(c1, "O")) != 1:
            continue
        o4, c2 = g.near(c1, "O")[0], g.near(c1, "C")
        c4 = [c for c in g.near(o4, "C") if c != c1]
        if len(c2) != 1 or len(c4) != 1:
            continue
        c2, c4 = c2[0], c4[0]
        c3 = [c for c in g.near(c2, "C") if c in g.near(c4, "C")]
        c5 = [c for c in g.near(c4, "C") if c not in c3]
        if len(c3) != 1 or len(c5) != 1:
            continue
        c3 = c3[0]
        out.append(("C1'", g.sign(c1, o4, g.near(c1, "N")[0], c2) * SUGAR[0]))
        if g.near(c2, "O"):
            out.append(("C2'", g.sign(c2, c1, c3, g.near(c2, "O")[0]) * SUGAR[1]))
        out.append(("C3'", g.sign(c3, c2, c4, g.near(c3, "O")[0]) * SUGAR[2]))
        out.append(("C4'", g.sign(c4, c3, o4, c5[0]) * SUGAR[3]))
    return out


# Sense (Graph.sign) of the natural isomers L-threonine, L-isoleucine and
# beta-D-ribose (the monomers of the last are also in stereo_expected.tsv).
THR, ILE, SUGAR = 1, 1, (-1, -1, -1, 1)


def main():
    if not shutil.which("obabel"):
        print("SKIPPED: obabel (Open Babel) is not installed")
        return 77
    bad, n = [], 0
    for rel, want in sorted(expected().items()):
        n += 1
        path = os.path.join(LIB, rel)
        if not os.path.exists(path):
            bad.append("%s: no such file" % rel)
            continue
        got = inchi(path)
        if "/m" not in want:
            got = re.sub("/m[01]/s1$", "", got)
        if got == want:
            continue
        have, ref = layers(got), layers(want)
        if have[0] != ref[0]:
            bad.append("%s: another constitution\n    is     %s\n    wanted %s" % (rel, got, want))
        else:
            bad.append("%s: another stereoisomer\n    is     /%s\n    wanted /%s" % (
                rel, have[1], ref[1]))
    units = 0
    for path in sorted(glob.glob(os.path.join(LIB, "Biomolecules", "**", "*.mvm"),
                                 recursive=True)
                       + glob.glob(os.path.join(LIB, "Teaching", "Fibres", "*.mvm"))):
        rel = os.path.relpath(path, LIB)
        g = Graph(*read(path))
        amino = "Amino_acids" in rel or "polyAla" in rel
        base = "Nucleobases" in rel
        found = residue_centres(g) if amino else sugar_centres(g)
        units += len(found)
        if not found and not base and "Glycine" not in rel:
            bad.append("%s: no stereocentre found" % rel)
        wrong = [name for name, sign in found if sign != 1]
        if wrong:
            bad.append("%s: not %s at %s" % (rel, "L" if amino else "beta-D", ", ".join(wrong)))
    for b in bad:
        print("FAIL", b)
    print("%d molecules against their InChI, %d centres of building blocks, %d wrong" % (
        n, units, len(bad)))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
