#!/usr/bin/env python3
"""results.h5 from MOPAC's .aux file against what MOPAC itself prints.

    tests/resultsh5/mopac_aux_test.py <ecce-results>

- the Slater functions as stored (order, sign and frame) give MOPAC's own
  overlap matrix, integrated here in prolate spheroidal coordinates;
- the electron density at arbitrary points is the same for a molecule and for
  the same molecule turned, which needs the right sign of every p and d function;
- the vibrations are as many as MOPAC counted: its zero-point energy;
- orbitals that are not the state are left out, and the file says so.
"""
import math
import os
import random
import subprocess
import sys
import tempfile

FX = os.path.join(os.path.dirname(os.path.abspath(__file__)), "fixtures")
BOHR = 0.529177210903
R3 = math.sqrt(3.0)
# Components of a shell in the order of results.h5 (m = 0, +1, -1, +2, -2),
# for a unit vector, without the factor sqrt((2l+1)/4pi).
ANGULAR = {0: [("S", lambda x, y, z: 1.0)],
           1: [("PX", lambda x, y, z: x), ("PY", lambda x, y, z: y), ("PZ", lambda x, y, z: z)],
           2: [("Z2", lambda x, y, z: (3*z*z - 1)/2), ("XZ", lambda x, y, z: R3*x*z),
               ("YZ", lambda x, y, z: R3*y*z), ("X2", lambda x, y, z: R3/2*(x*x - y*y)),
               ("XY", lambda x, y, z: R3*x*y)]}
bad = 0


def check(ok, what):
    global bad
    print(("ok    " if ok else "FAIL  ") + what)
    bad += not ok


def dump(exe, name):
    with tempfile.TemporaryDirectory() as tmp:
        h5 = os.path.join(tmp, "r.h5")
        subprocess.run([exe, "convert", os.path.join(FX, name), h5], check=True, stdout=subprocess.DEVNULL)
        out = subprocess.run([exe, "dump", h5], check=True, stdout=subprocess.PIPE, text=True).stdout
    d = {}
    for line in out.splitlines():
        key, _, rest = line.partition(" ")
        d[key] = rest
    return d


def nums(d, key):
    return [float(t) for t in d[key].split()[1:]] if key in d else []


def aux(name, key, last=True):
    """The values under a heading of the .aux file, as text."""
    found = []
    with open(os.path.join(FX, name)) as f:
        for line in f:
            if line.startswith(" ") and "=" in line and line[1:2].isupper():
                on = line[1:].split(":")[0].split("[")[0].split("=")[0] == key
                if on:
                    found.append(line.split("=", 1)[1].split())
            elif line.startswith(" #"):
                continue
            elif found and on:
                found[-1] += line.split()
    return found[-1 if last else 0]


def functions(d):
    xyz = nums(d, "geometry/coord")
    out = []
    for at, l, n, z in zip(*(nums(d, "basis/" + k) for k in ("shell_nucleus", "shell_ang_mom", "shell_n", "exponent"))):
        at, l, n = int(at), int(l), int(n)
        norm = (2*z)**(n + 0.5)/math.sqrt(math.factorial(2*n))*math.sqrt((2*l + 1)/(4*math.pi))
        for name, y in ANGULAR[l]:
            out.append((at, name, xyz[3*at:3*at + 3], n, z, norm, y))
    return out


def value(f, p):
    x, y, z = (p[k] - f[2][k] for k in range(3))
    r = math.sqrt(x*x + y*y + z*z) or 1e-12
    return f[5]*r**(f[3] - 1)*math.exp(-f[4]*r)*f[6](x/r, y/r, z/r)


def legendre(n):
    out = []
    for i in range(n):
        x = math.cos(math.pi*(i + 0.75)/(n + 0.5))
        for _ in range(50):
            p, q = 1.0, x
            for k in range(2, n + 1):
                p, q = q, ((2*k - 1)*x*q - (k - 1)*p)/k
            dq = n*(x*q - p)/(x*x - 1)
            x, old = x - q/dq, x
            if abs(x - old) < 1e-15:
                break
        out.append((x, 2/((1 - x*x)*dq*dq)))
    return out


def points(a, b):
    """Points and weights for a product of functions on two centres."""
    d = [b[k] - a[k] for k in range(3)]
    R = math.sqrt(sum(t*t for t in d))
    w = [t/R for t in d]
    s = [1.0, 0.0, 0.0] if abs(w[0]) < 0.7 else [0.0, 1.0, 0.0]
    dot = sum(s[k]*w[k] for k in range(3))
    u = [s[k] - dot*w[k] for k in range(3)]
    n = math.sqrt(sum(t*t for t in u))
    u = [t/n for t in u]
    v = [w[1]*u[2] - w[2]*u[1], w[2]*u[0] - w[0]*u[2], w[0]*u[1] - w[1]*u[0]]
    far = 24.0/R                      # r_a + r_b up to 24 bohr and more
    for t, wt in legendre(28):
        t = (t + 1)/2
        xi, wx = 1 + far*t*t, wt/2*far*2*t
        for eta, we in legendre(20):
            rho = R/2*math.sqrt((xi*xi - 1)*(1 - eta*eta))
            along = R/2*(1 + xi*eta)
            for k in range(8):        # exact up to cos(4 phi): two d functions
                c, q = math.cos(math.pi*(k + 0.5)/4), math.sin(math.pi*(k + 0.5)/4)
                yield ([a[i] + along*w[i] + rho*(c*u[i] + q*v[i]) for i in range(3)],
                       wx*we*math.pi/4*(R/2)**3*(xi*xi - eta*eta))


def overlaps(exe, name):
    d = dump(exe, name)
    fs = functions(d)
    atom, kind = [int(t) - 1 for t in aux(name, "AO_ATOMINDEX")], aux(name, "ATOM_SYMTYPE")
    packed = [float(t) for t in aux(name, "OVERLAP_MATRIX")]
    where, seen = [], {}
    for a, k in zip(atom, kind):      # MOPAC's place of every stored function
        seen[(a, k)] = len(seen)
    where = [seen[(f[0], f[1])] for f in fs]
    check(len(packed) == len(fs)*(len(fs) + 1)//2, "%s: %d functions" % (name, len(fs)))
    worst, largest, dmax = 0.0, 0.0, 0.0
    atoms = sorted(set(atom))
    for a in atoms:
        for b in atoms:
            if b >= a:
                continue
            ia = [i for i, f in enumerate(fs) if f[0] == a]
            ib = [i for i, f in enumerate(fs) if f[0] == b]
            S = {(i, j): 0.0 for i in ia for j in ib}
            for p, w in points(fs[ia[0]][2], fs[ib[0]][2]):
                va, vb = [value(fs[i], p)*w for i in ia], [value(fs[j], p) for j in ib]
                for i, x in zip(ia, va):
                    for j, y in zip(ib, vb):
                        S[i, j] += x*y
            for (i, j), s in S.items():
                p, q = max(where[i], where[j]), min(where[i], where[j])
                worst = max(worst, abs(s - packed[p*(p + 1)//2 + q]))
                largest = max(largest, abs(s))
                if fs[i][3] and len(fs[i][1]) == 2 and fs[i][1][0] != "P" or fs[j][1][0] in "ZX" or fs[j][1] == "YZ":
                    dmax = max(dmax, abs(s))
    print("      largest overlap %.3f, with a d function %.3f" % (largest, dmax))
    check(worst < 2e-4, "%s: the stored Slater functions give MOPAC's overlap matrix (worst %.1e)" % (name, worst))
    return dmax


def density(d, points_, only_d=False):
    fs = functions(d)
    n = len(fs)
    out = [0.0]*len(points_)
    k = 0
    while "mo/%d/coefficient" % k in d:
        c, occ = nums(d, "mo/%d/coefficient" % k), nums(d, "mo/%d/occupation" % k)
        for m, p in enumerate(points_):
            v = [0.0 if only_d and f[1][0] in "SP" else value(f, p) for f in fs]
            for i, o in enumerate(occ):
                if o:
                    out[m] += o*sum(c[i*n + a]*v[a] for a in range(n))**2
        k += 1
    return out


def turned(exe):
    a, b = dump(exe, "mopac_ch2fcl_a.aux"), dump(exe, "mopac_ch2fcl_b.aux")
    # the matrix the second input was made with
    T = [[0.36, 0.48, -0.8], [-0.8, 0.6, 0.0], [0.48, 0.64, 0.6]]
    xa, xb = nums(a, "geometry/coord"), nums(b, "geometry/coord")
    rnd = random.Random(690)
    pa = [[xa[3*(m % 5) + k] + rnd.gauss(0, 1.2) for k in range(3)] for m in range(60)]
    pb = [[sum(T[i][k]*p[k] for k in range(3)) for i in range(3)] for p in pa]
    check(max(abs(sum(T[i][k]*xa[3*m + k] for k in range(3)) - xb[3*m + i]) for m in range(5) for i in range(3)) < 1e-5,
          "the second molecule is the first, turned")
    for only_d in (False, True):
        ra, rb = density(a, pa, only_d), density(b, pb, only_d)
        big, worst = max(ra), max(abs(x - y) for x, y in zip(ra, rb))
        check(big > 1e-5 and worst < 1e-4*big, "the density%s turns with the molecule (largest %.1e, worst %.1e)"
              % (" of the d functions" if only_d else "", big, worst))


def vibrations(exe, name, count):
    f = nums(dump(exe, name), "vib/0/frequency")
    zpe = float(aux(name, "ZERO_POINT_ENERGY")[0])
    mine = sum(x for x in f if x > 0)/2*627.509474063/219474.6313702
    check(len(f) == count and abs(mine - zpe) < 2e-3,
          "%s: %d vibrations, zero-point energy %.3f, MOPAC %.3f kcal/mol" % (name, len(f), mine, zpe))


def main():
    exe = os.path.abspath(sys.argv[1])
    check(overlaps(exe, "mopac_ch2fcl_b.aux") > 0.05, "  the d functions of Cl take part")
    overlaps(exe, "mopac_o2.aux")
    turned(exe)
    vibrations(exe, "mopac_ch2fcl.aux", 9)
    vibrations(exe, "mopac_co2_cosmo.aux", 4)
    vibrations(exe, "mopac_co2_bent.aux", 4)    # 0.002 A off the line, which MOPAC takes as linear
    vibrations(exe, "mopac_n2o.aux", 4)
    for name, why in (("mopac_ci.aux", "a C.I. state has several configurations"),
                      ("mopac_mos2.aux", "do not give the populations MOPAC prints")):
        d = dump(exe, name)
        check("mo/0/coefficient" not in d and why in d.get("provenance/orbitals", ""), "%s: no orbitals: %s"
              % (name, d.get("provenance/orbitals", "")))
        check(len(nums(d, "charges/mopac")) > 0, "%s: charges" % name)
    d = dump(exe, "mopac_atom.aux")
    check(len(nums(d, "mo/1/occupation")) == 4 and "vib/0/frequency" not in d, "mopac_atom.aux: orbitals of both spins, no vibration")
    print("%d failed" % bad)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
