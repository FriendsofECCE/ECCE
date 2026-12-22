#!/usr/bin/env python3
"""Tests of the ecce-pw program: run_tests.py ECCE-PW PSEUDO-DIR files|reference"""
import cmath
import glob
import json
import math
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))


def run(*args):
    return subprocess.run(args, stdout=subprocess.PIPE, stderr=subprocess.PIPE, universal_newlines=True)


def files(exe, pseudo):
    """Every bundled file is accepted without a warning; bad calls fail."""
    paths = sorted(glob.glob(os.path.join(pseudo, "*", "*.upf")))
    out = run(exe, "check", *paths)
    print(out.stdout + out.stderr)
    good = len(paths) >= 11 and out.returncode == 0 and out.stdout.count("result             ok") == len(paths)
    good &= run(exe, "check", os.path.join(pseudo, "README.md")).returncode == 1
    good &= run(exe, "check", os.path.join(pseudo, "none.upf")).returncode == 1
    good &= run(exe).returncode == 2
    good &= run(exe, "form", paths[0], "-1").returncode == 1
    return good


def reference(exe, pseudo):
    """The local potential of a crystal on Quantum ESPRESSO's FFT grid
    (pp.x plot_num=2), from this program's form factors by a Fourier sum."""
    good = True
    with open(os.path.join(HERE, "qe_reference.json")) as f:
        cases = json.load(f)["cases"]
    for c in cases:
        alat, atoms = c["alat"], c["atoms"]
        volume = alat ** 3 / 4                      # fcc cells
        tpiba2 = (2 * math.pi / alat) ** 2
        # Reciprocal vectors of ibrav=2 in 2 pi/alat, dual to its a1, a2, a3.
        b = [(-1, -1, 1), (1, 1, 1), (-1, 1, -1)]
        shells = {}
        top = 2 + int(math.sqrt(c["ecutrho"] / tpiba2))
        for h in range(-top, top + 1):
            for k in range(-top, top + 1):
                for l in range(-top, top + 1):
                    g = [h * b[0][x] + k * b[1][x] + l * b[2][x] for x in range(3)]
                    g2 = sum(x * x for x in g)
                    if g2 * tpiba2 <= c["ecutrho"]:
                        s = sum(cmath.exp(-2j * math.pi * sum(g[x] * t[x] for x in range(3))) for t in atoms)
                        shells.setdefault(g2, []).append((h, k, l, s))
        g2s = sorted(shells)
        out = run(exe, "form", os.path.join(pseudo, c["pseudo"]), *["%.17g" % math.sqrt(x * tpiba2) for x in g2s])
        rows = [[float(x) for x in line.split()] for line in out.stdout.splitlines()[1:]]
        v = {g2: 2 * (row[1] + row[2]) / volume for g2, row in zip(g2s, rows)}     # Ry
        mean = v[0] * len(atoms)
        worst = 0.0
        for i, j, k, value in c["points"]:
            n = c["grid"]
            total = sum(v[g2] * (s * cmath.exp(2j * math.pi * (h * i + kk * j + l * k) / n)).real
                        for g2, hs in shells.items() for h, kk, l, s in hs)
            worst = max(worst, abs(total - value))
        print("%s: mean %.9f Ry, QE %.9f; largest difference at %d points %.1e Ry (limit %.0e)"
              % (c["pseudo"], mean, c["mean"], len(c["points"]), worst, c["limit"]))
        good &= worst < c["limit"] and abs(mean - c["mean"]) < c["limit"]
    return good


if __name__ == "__main__":
    ok = {"files": files, "reference": reference}[sys.argv[3]](sys.argv[1], sys.argv[2])
    print("ok" if ok else "FAIL")
    sys.exit(0 if ok else 1)
