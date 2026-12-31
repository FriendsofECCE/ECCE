#!/usr/bin/env python3
"""ecce-contacts (C++, src/util/genutil/Contacts.C) against scripts/ecce_contacts.py,
the module ecce-ensemble and ecce-si-export import: the same bytes for every
option (the hydrogen-bond criteria included) on ions in water, ligands of two kinds, ensembles with and without
energies, and a PDB file.

Usage: parity_test.py --cli build/ecce-contacts [FILE...]
"""
import argparse
import math
import os
import random
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SCRIPT = os.path.join(HERE, "..", "..", "scripts", "ecce_contacts.py")
OPTIONS = [f + o for f in ([], ["--format", "csv"], ["--format", "json"])
           for o in ([], ["--hbonds"], ["--group"], ["--group", "--hbonds"],
                     ["--cutoff-extra", "0.4", "--hbonds"],
                     ["--hbonds", "--hbond-distance", "3.1", "--hbond-angle", "40"],
                     ["--group", "--hbonds", "--hbond-distance=3.2"])]


def box(rng, ions, others, n, side):
    """Ions, ClO4 and N/S/Cl atoms with n randomly turned waters, no overlaps."""
    atoms = []

    def free(p, d):
        return all(math.dist(p, a[1:]) > d for a in atoms)

    def place(el, d=2.0):
        while True:
            p = [rng.uniform(-side, side) for _ in range(3)]
            if free(p, d):
                atoms.append((el,) + tuple(p))
                return p

    def turn():
        v = [rng.gauss(0, 1) for _ in range(3)]
        r = math.hypot(*v)
        return [x / r for x in v]

    for el in ions + others:
        p = place(el)
        if el == "Cl" and rng.random() < 0.5:
            for s in ((1, 1, 1), (1, -1, -1), (-1, 1, -1), (-1, -1, 1)):
                atoms.append(("O",) + tuple(p[k] + 0.84 * s[k] for k in range(3)))
    for _ in range(n):
        p, u, v = place("O"), turn(), turn()
        d = sum(a * b for a, b in zip(u, v))
        v = [b - d * a for a, b in zip(u, v)]
        r = math.hypot(*v)
        v = [x / r for x in v]
        for s in (1, -1):
            c, w = math.cos(math.radians(52.25)), s * math.sin(math.radians(52.25))
            atoms.append(("H",) + tuple(p[k] + 0.96 * (c * u[k] + w * v[k])
                                        for k in range(3)))
    return atoms


def xyz(atoms, comment=""):
    return "%d\n%s\n" % (len(atoms), comment) + "".join(
        "%s %.5f %.5f %.5f\n" % a for a in atoms)


def pdb(frames):
    out = ""
    for i, atoms in enumerate(frames):
        out += "MODEL %8d\n" % (i + 1)
        for k, (el, x, y, z) in enumerate(atoms):
            out += "HETATM%5d %-4s LIG A   1    %8.3f%8.3f%8.3f  1.00  0.00          %2s\n" % (
                k + 1, el, x, y, z, el if k % 2 else "")
        out += "ENDMDL\n"
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cli", required=True)
    ap.add_argument("files", nargs="*")
    a = ap.parse_args()
    rng = random.Random(693)
    fails = rows = 0
    env = dict(os.environ, PYTHONIOENCODING="utf-8")
    with tempfile.TemporaryDirectory(prefix="contacts-parity-") as tmp:
        files = list(a.files)

        def put(name, text):
            files.append(os.path.join(tmp, name))
            with open(files[-1], "w", encoding="utf-8", newline="") as f:
                f.write(text)

        kinds = (["Na", "K"], ["Li"], ["Fe2+", "Zn"], [], ["Mg", "Cs", "Ca"])
        boxes = [box(rng, k, ["Cl", "N", "S", "Cl"], 40, 5.5) for k in kinds]
        for i, b in enumerate(boxes):
            put("box%d.xyz" % i, xyz(b))
        put("crlf.xyz", xyz(boxes[0]).replace("\n", "\r\n"))
        small = [box(rng, ["Na"], ["Cl"], 5, 2.6) for _ in range(12)]
        put("crest.xyz", "".join(xyz(s, "  %.8f" % (-20 - rng.random() / 300))
                                 for s in small))
        put("rank.xyz", "".join(xyz(s, "energy: 0 relative: %.6f" % (i % 5))
                                for i, s in enumerate(small)))
        put("noenergy.xyz", "".join(xyz(s) + "\n" for s in small))
        put("some.xyz", "".join(xyz(s, "" if i % 3 else "-1.%d" % i)
                                for i, s in enumerate(small)))
        put("models.pdb", pdb(small))
        put("one.pdb", pdb(small[:1]))
        put("empty.xyz", "\n")
        for f in files:
            for o in OPTIONS:
                py = subprocess.run([sys.executable, SCRIPT, f] + o,
                                    capture_output=True, env=env)
                cc = subprocess.run([a.cli, f] + o, capture_output=True)
                rows += py.stdout.count(b"\n")
                if (py.returncode, py.stdout.replace(b"\r\n", b"\n")) != (
                        cc.returncode, cc.stdout):
                    fails += 1
                    p, c = py.stdout.splitlines(), cc.stdout.splitlines()
                    where = next((i for i, (x, y) in enumerate(zip(p, c)) if x != y),
                                 min(len(p), len(c)))
                    print("FAIL", os.path.basename(f), " ".join(o),
                          "exit", py.returncode, cc.returncode, "line", where + 1,
                          p[where:where + 1], c[where:where + 1])
        for bad in (["--format", "xml", files[0]], ["--nothing", files[0]], []):
            if subprocess.run([a.cli] + bad, capture_output=True).returncode != 2:
                fails += 1
                print("FAIL accepted", bad)
    print("%d files, %d options, %d lines compared, %d differ"
          % (len(files), len(OPTIONS), rows, fails))
    # An empty comparison would pass as well.
    return 1 if fails or rows < 1000 else 0


if __name__ == "__main__":
    sys.exit(main())
