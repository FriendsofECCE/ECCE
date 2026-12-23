#!/usr/bin/env python3
"""Potential energy distribution (#486): VibPed through `vibanalysis_cli ped`.

    tests/modecomp/ped_test.py --cli build-cmake/vibanalysis_cli

ped/*.hess are ORCA's Hessian files (HF/def2-SVP, own minimum; nh3planar the
planar saddle point; nma PBE0, the calculation of nma_trans_freq.out), cut to
the blocks read here.  What is checked against
something other than the code itself: the frequencies against ORCA's, water
against the textbook G matrix of a bent XY2 molecule (Wilson, Decius, Cross),
N-methylacetamide against the amide assignments cited in run_tests.py.
ped/shapes.xyz holds structures for which only the coordinate set is at
stake; they get an arbitrary Hessian.

Exit 1 on a failure.
"""
import argparse
import math
import os
import random
import re
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
BOHR = 0.529177210903
TO_CM = 5140.4871       # sqrt(hartree/(bohr^2 amu)) in cm-1
failures = []


def check(ok, text):
    print(("ok   " if ok else "FAIL ") + text)
    if not ok:
        failures.append(text)


class Mol:
    def __init__(self, el, xyz, mass=None, hess=None, freqs=(), modes=()):
        self.el, self.xyz, self.mass, self.hess = el, xyz, mass, hess
        self.freqs, self.modes = list(freqs), list(modes)

    def text(self, triangle=False):
        n = len(self.el)
        out = ["%d" % n]
        out += ["%s %.10f %.10f %.10f" % ((e,) + tuple(p)) for e, p in zip(self.el, self.xyz)]
        if self.mass:
            out.append("masses " + " ".join("%r" % m for m in self.mass))
        h = [self.hess[i][j] for i in range(3*n) for j in range(i if triangle else 0, 3*n)]
        out.append("hessian %d %s" % (len(h), " ".join("%.12g" % v for v in h)))
        if self.freqs:
            out.append("modes %d" % len(self.freqs))
            for f, d in zip(self.freqs, self.modes):
                out.append("%r %s" % (f, " ".join("%r" % v for v in d)))
        return "\n".join(out) + "\n"

    def turned(self):
        """In another orientation."""
        a, b = 0.7, 1.1
        ca, sa, cb, sb = math.cos(a), math.sin(a), math.cos(b), math.sin(b)
        r = [[ca, -sa, 0], [sa*cb, ca*cb, -sb], [sa*sb, ca*sb, cb]]
        n = len(self.el)

        def rot(v):
            return [sum(r[i][k]*v[k] for k in range(3)) for i in range(3)]
        half = [[sum(r[i % 3][k]*self.hess[i//3*3 + k][j] for k in range(3))
                 for j in range(3*n)] for i in range(3*n)]
        h = [[sum(r[j % 3][k]*half[i][j//3*3 + k] for k in range(3))
              for j in range(3*n)] for i in range(3*n)]
        return Mol(self.el, [rot(p) for p in self.xyz], self.mass, h, self.freqs,
                   [sum((rot(d[3*a:3*a+3]) for a in range(n)), []) for d in self.modes])

    def shuffled(self, seed):
        n = len(self.el)
        o = list(range(n))
        random.Random(seed).shuffle(o)
        c = [3*a + k for a in o for k in range(3)]
        return Mol([self.el[a] for a in o], [self.xyz[a] for a in o],
                   self.mass and [self.mass[a] for a in o],
                   [[self.hess[i][j] for j in c] for i in c], self.freqs,
                   [[d[i] for i in c] for d in self.modes]), o


def read_hess(name):
    blocks = {}
    for b in re.split(r"^\$", open(os.path.join(HERE, "ped", name + ".hess")).read(),
                      flags=re.M)[1:]:
        head, body = b.split("\n", 1)
        blocks[head.strip()] = [l.split() for l in body.splitlines()
                                if l.strip() and l[0] != "#"]

    def matrix(rows, ncol):
        size = int(rows[0][0])
        m = [[0.0]*ncol for _ in range(size)]
        cols = []
        for r in rows[1:]:
            if all(re.fullmatch(r"\d+", t) for t in r):
                cols = [int(t) for t in r]
            else:
                for c, v in zip(cols, r[1:]):
                    m[int(r[0])][c] = float(v)
        return m
    atoms = blocks["atoms"][1:]
    freqs = [float(r[1]) for r in blocks["vibrational_frequencies"][1:]]
    size = 3*len(atoms)
    modes = []
    if "normal_modes" in blocks:
        m = matrix(blocks["normal_modes"], size)
        modes = [[m[i][k] for i in range(size)] for k in range(size)]
    mol = Mol([a[0] for a in atoms], [[float(v)*BOHR for v in a[2:5]] for a in atoms],
              [float(a[1]) for a in atoms], matrix(blocks["hessian"], size),
              freqs if modes else (), modes)
    mol.listed = freqs
    return mol


def read_shapes():
    lines = open(os.path.join(HERE, "ped", "shapes.xyz")).read().splitlines()
    while lines:
        n, name = int(lines[0]), lines[1]
        at = [l.split() for l in lines[2:n+2]]
        lines = lines[n+2:]
        rng = random.Random(name)
        m = [[rng.gauss(0, 1) for _ in range(3*n)] for _ in range(3*n)]
        h = [[0.02*sum(a*b for a, b in zip(r, s)) for s in m] for r in m]
        yield name, Mol([a[0] for a in at], [[float(v) for v in a[1:]] for a in at], None, h)


class Ped:
    def __init__(self, cli, env, mol, triangle=False):
        with tempfile.TemporaryDirectory(prefix="ped-") as tmp:
            path = os.path.join(tmp, "in.txt")
            with open(path, "w") as f:
                f.write(mol.text(triangle))
            p = subprocess.run([cli, path, "ped"], capture_output=True, text=True, env=env)
        rows = [l.split("\t") for l in p.stdout.splitlines()]
        self.message = rows[0][1] if rows and rows[0][0] == "message" else ""
        self.rest = rows[1:] if self.message else []
        self.ok = p.returncode == 0 and not self.message and bool(rows)
        self.names, self.modes = [], []
        if self.ok:
            self.n = int(rows[0][1])
            self.names = rows[1][1:]
            self.members = [int(v) for v in rows[2][1:]]
            self.modes = [(float(r[1]), r[2], float(r[3]), [float(v) for v in r[4:]])
                          for r in rows[3:]]

    def vib(self):
        return sorted(m for m in self.modes if m[1] != "rigid")

    def share(self, mode, *words):
        return sum(p for n, p in zip(self.names, mode[3]) if any(w in n for w in words))

    def show(self, mode, least=5):
        top = sorted(zip(mode[3], self.names), key=lambda t: -abs(t[0]))
        return ", ".join("%s %.0f" % (n, p) for p, n in top if abs(p) >= least)


def water_by_hand(mol, ped):
    """Wilson's G for XY2; F from moving one hydrogen at a time."""
    o = mol.el.index("O")
    h = [a for a in range(3) if a != o]
    r, u = [], []
    for a in h:
        d = [x-y for x, y in zip(mol.xyz[a], mol.xyz[o])]
        r.append(math.sqrt(sum(v*v for v in d))/BOHR)
        u.append([v/BOHR/r[-1] for v in d])
    c = sum(a*b for a, b in zip(*u))
    s = math.sqrt(1 - c*c)
    p = [[(c*u[i][k] - u[1-i][k])/s for k in range(3)] for i in range(2)]   # opens the angle

    def f(i, a, j, b):
        return sum(a[k]*mol.hess[3*h[i]+k][3*h[j]+l]*b[l] for k in range(3) for l in range(3))
    R = sum(r)/2
    frr, frr2 = f(0, u[0], 0, u[0]), f(0, u[0], 1, u[1])
    fra, faa = f(0, u[0], 0, p[0])*R, f(0, p[0], 0, p[0])*R*R
    mh, mo = 1/mol.mass[h[0]], 1/mol.mass[o]
    #  A1: S1 = (r1+r2)/sqrt2, S2 = angle.  B2: S3 = (r1-r2)/sqrt2.
    F = [[frr+frr2, math.sqrt(2)*fra], [math.sqrt(2)*fra, faa]]
    G = [[mh+mo*(1+c), -math.sqrt(2)*mo*s/R],
         [-math.sqrt(2)*mo*s/R, 2*(mh+mo*(1-c))/R**2]]
    gf = [[sum(G[i][k]*F[k][j] for k in range(2)) for j in range(2)] for i in range(2)]
    tr, det = gf[0][0]+gf[1][1], gf[0][0]*gf[1][1]-gf[0][1]*gf[1][0]
    want = []
    for sign in (-1, 1):
        lam = tr/2 + sign*math.sqrt(tr*tr/4 - det)
        v = [gf[0][1], lam-gf[0][0]]                  # GF L = L lambda
        fv = sum(v[i]*F[i][j]*v[j] for i in range(2) for j in range(2))
        n = lam/fv                                    # L^T F L = lambda
        want.append((TO_CM*math.sqrt(lam), 100*frr*v[0]**2*n/lam, 100*faa*v[1]**2*n/lam))
    lam = (mh+mo*(1-c))*(frr-frr2)
    want.append((TO_CM*math.sqrt(lam), 100*frr*(mh+mo*(1-c))/lam, 0.0))
    for (nu, st, be), m in zip(want, ped.vib()):
        got = (m[0], ped.share(m, "stretch"), ped.share(m, "scissor", "bend"))
        check(abs(nu-got[0]) < 0.1 and abs(st-got[1]) < 0.1 and abs(be-got[2]) < 0.1,
              "water by hand %.1f cm-1: stretches %.1f, bend %.1f; program %.1f: %.1f, %.1f"
              % ((nu, st, be) + got))


def same(a, b):
    """The same shares, mode by mode, whatever the rows are called."""
    return a.ok and b.ok and all(
        abs(x[0]-y[0]) < 0.05 and
        all(abs(p-q) < 0.3 for p, q in zip(sorted(x[3]), sorted(y[3])))
        for x, y in zip(a.modes, b.modes))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cli", required=True)
    ap.add_argument("--show", action="store_true", help="print every mode")
    args = ap.parse_args()
    cli = os.path.abspath(args.cli)
    if not os.access(cli, os.X_OK):
        print("FAIL: %s is not built" % cli)
        return 1
    home = tempfile.mkdtemp(prefix="ped-home-")
    env = dict(os.environ, ECCE_HOME=REPO, HOME=home, ECCE_REALUSERHOME=home,
               ECCE_REALUSER="ped")

    peds = {}
    for name in ("water", "co2", "ethene", "nh3planar", "benzene", "nma"):
        mol = read_hess(name)
        ped = Ped(cli, env, mol)
        peds[name] = (mol, ped)
        check(ped.ok, name + ": a table" + (" (%s)" % ped.message if ped.message else ""))
        if not ped.ok:
            continue
        want = sorted(f for f in mol.listed if f != 0)
        got = [m[0] for m in ped.vib()]
        nvib = 3*len(mol.el) - (5 if name == "co2" else 6)
        worst = max(abs(a-b) for a, b in zip(want, got))
        check(ped.n == nvib == len(got) == len(want) == sum(ped.members) and worst < 0.1,
              "%s: %d coordinates, frequencies within %.3f cm-1 of the Cartesian ones"
              % (name, ped.n, worst))
        check(all(abs(m[2] + sum(m[3]) - 100) < 0.2 for m in ped.vib()),
              name + ": shares and cross terms add up to 100")
        check(same(ped, Ped(cli, env, mol, triangle=True)), name + ": upper triangle, same table")
        turned = Ped(cli, env, mol.turned())
        check(same(ped, turned) and turned.names == ped.names, name + ": turned, same table")
        check(all(same(ped, Ped(cli, env, mol.shuffled(s)[0])) for s in (1, 2, 3)),
              name + ": atoms in another order, same shares")
        if args.show:
            for m in ped.vib():
                print("     %8.1f %-9s cross %5.1f  %s" % (m[0], m[1], m[2], ped.show(m)))

    if not failures:
        water_by_hand(*peds["water"])

        ped = peds["co2"][1]
        v = ped.vib()
        check(all(ped.share(m, "linear bend") > 99 for m in v[:2]) and
              all(ped.share(m, "linear bend") < 0.1 for m in v[2:]),
              "CO2: two bends, then two stretches")

        ped = peds["ethene"][1]
        twist = max(ped.vib(), key=lambda m: ped.share(m, "torsion"))
        cc = [m for m in ped.vib() if 1700 < m[0] < 1950][0]
        check(ped.share(twist, "torsion") > 99, "ethene: one mode is the torsion alone")
        check(ped.share(cc, "C1–C2 stretch") > 50, "ethene: %.0f cm-1 mostly C=C (%s)"
              % (cc[0], ped.show(cc)))

        ped = peds["nh3planar"][1]
        im = [m for m in ped.vib() if m[1] == "imaginary"]
        check(len(im) == 1 and im[0][0] < 0 and ped.share(im[0], "out-of-plane") > 99,
              "planar ammonia: the imaginary mode is the out-of-plane one")

        ped = peds["benzene"][1]
        top = ped.vib()[-6:]
        check(all(ped.share(m, "H7 stretch", "H8 stretch", "H9 stretch", "H10 stretch",
                            "H11 stretch", "H12 stretch") > 95 for m in top),
              "benzene: the six highest modes are the C-H stretches")

        ped = peds["nma"][1]
        a1 = max(ped.vib(), key=lambda m: ped.share(m, "C2–O3 stretch"))
        check(ped.share(a1, "C2–O3 stretch") > 60 and a1[0] > 1700,
              "amide I %.0f cm-1: %s" % (a1[0], ped.show(a1)))
        #  In the harmonic gas-phase molecule the N-H bend is spread over
        #  several modes with the methyl deformations, so amide II is the pair
        #  C-N stretch + N-H bend but the N-H bend is not its largest part.
        def pair(m):
            return (ped.share(m, "N4\u2013H9 in-plane bend"),
                    ped.share(m, "C2\u2013N4 stretch"))
        a2 = [m for m in ped.vib() if m[0] < a1[0] - 1][-1]
        nh, cn = pair(a2)
        check(min(nh, cn) > 15 and nh + cn > 40,
              "amide II %.0f cm-1: %s" % (a2[0], ped.show(a2)))
        #  CD3 in place of CH3 moves those deformations away: the textbook band.
        mol = read_hess("nma")
        mol.freqs, mol.modes = [], []
        mol.mass = [2.014 if e == "H" and i != 8 else w
                    for i, (e, w) in enumerate(zip(mol.el, mol.mass))]
        ped = Ped(cli, env, mol)
        a2 = [m for m in ped.vib() if m[0] < 1700][-1] if ped.ok else None
        check(a2 and min(pair(a2)) > 30 and sum(pair(a2)) > 65,
              "amide II with CD3 groups: %s" % (a2 and "%.0f cm-1: %s" % (a2[0], ped.show(a2))))

        #  Frequencies of another calculation: refused, and the composition
        #  that needs no Hessian follows.
        mol = read_hess("nma")
        mol.freqs = [f*1.05 for f in mol.freqs]
        other = Ped(cli, env, mol)
        check("the calculation lists" in other.message and other.rest and
              other.rest[0][0] == "coords", "other frequencies: " + other.message)

    for name, mol in read_shapes():
        ped = Ped(cli, env, mol)
        if name.startswith("refuse"):
            word = name.split()[1].rstrip(":")
            check(word in ped.message, "%s: %s" % (name, ped.message or "a table"))
            continue
        linear = name in ("hydrogen chloride", "ethyne")
        ok = ped.ok and ped.n == 3*len(mol.el) - (5 if linear else 6)
        check(ok, "%s: %s" % (name, "%d coordinates" % ped.n if ok else ped.message))
        if args.show and ok:
            print("     " + "; ".join(ped.names))

    print("%d failure(s)" % len(failures))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
