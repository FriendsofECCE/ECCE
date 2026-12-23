#!/usr/bin/env python3
"""A long molecule for the Density Map's layout test (#1433): all-trans
dodecahexaene, C12H14, HF/STO-3G from a real ECCE-QM run.  Run from the
repository root with ecce-qm findable (ECCE_QM=build-cmake/src/qm/ecce-qm)
and ECCE_BASIS_DIR=data/admin/basissets.

    make_long_fixtures.py [NAME XYZFILE OUTDIR]     another molecule, elsewhere
"""
import math
import os
import shutil
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(ROOT, "tests", "modiagram"))
import make_densitymap_fixtures as conv   # noqa: E402
import makecalc                           # noqa: E402


def polyene(n):
    """Planar all-trans C(n)H(n+2) with alternating bonds, 124 degree angles."""
    half = math.radians(28.0)          # each bond's angle to the chain axis
    carbons, x, y = [(0.0, 0.0)], 0.0, 0.0
    for i in range(n - 1):
        r = 1.34 if i % 2 == 0 else 1.45
        x += r * math.cos(half)
        y += r * math.sin(half) * (1 if i % 2 == 0 else -1)
        carbons.append((x, y))
    atoms = [("C", a, b, 0.0) for a, b in carbons]
    for i, (a, b) in enumerate(carbons):
        side = -1 if i % 2 == 0 else 1
        atoms.append(("H", a, b + side * 1.09, 0.0))
    dx, dy = 1.09 * math.cos(half), 1.09 * math.sin(half)
    atoms.append(("H", carbons[0][0] - dx, carbons[0][1] + dy, 0.0))
    s = 1 if (n - 1) % 2 == 0 else -1
    atoms.append(("H", carbons[-1][0] + dx, carbons[-1][1] + s * dy, 0.0))
    return atoms


def readXyz(path):
    return [(f[0], float(f[1]), float(f[2]), float(f[3]))
            for f in (row.split() for row in open(path).read().split("\n")[2:]) if len(f) >= 4]


def make(name, atoms, out):
    makecalc.MOLECULES[name] = atoms
    work = tempfile.mkdtemp(prefix="long-fixture-", dir=os.path.dirname(out))
    try:
        sys.argv = ["makecalc.py", "ecceqm", name, "0", os.path.join(work, "raw"),
                    "--no-rotate", "--method", "hf", "--basis", "STO-3G"]
        makecalc.main()
        conv.SRC = work
        conv.convert(name, "raw", out)
    finally:
        shutil.rmtree(work, ignore_errors=True)


if __name__ == "__main__":
    if len(sys.argv) == 4:
        make(sys.argv[1], readXyz(sys.argv[2]), os.path.abspath(sys.argv[3]))
    else:
        dst = os.path.join(HERE, "long-fixtures")
        os.makedirs(dst, exist_ok=True)
        make("polyene", polyene(12), os.path.join(dst, "polyene"))
    print("ok")
