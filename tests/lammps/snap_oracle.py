"""The energy of a linear SNAP potential, from its two files and the definition
(Thompson et al., J. Comput. Phys. 285, 316 (2015)): rotation matrices as
polynomials and Clebsch-Gordan coefficients from their sum, not LAMMPS'
recursion.  With the ZBL repulsion, switched as LAMMPS' manual gives it."""
import itertools
import math
from functools import lru_cache

import numpy

F = math.factorial


@lru_cache(None)
def clebsch(j1, j2, j):
    """C[m1, m2] of j1 + j2 -> j; the numbers are doubled spins, m from 0."""
    c = numpy.zeros((j1 + 1, j2 + 1))
    for a, b in itertools.product(range(j1 + 1), range(j2 + 1)):
        m1, m2 = 2 * a - j1, 2 * b - j2
        m = m1 + m2
        if abs(m) > j:
            continue
        h = lambda x: x // 2                                       # noqa: E731
        total = 0.0
        for k in range(h(j1 + j2 - j) + 1):
            parts = (k, h(j1 + j2 - j) - k, h(j1 - m1) - k, h(j2 + m2) - k, h(j - j2 + m1) + k, h(j - j1 - m2) + k)
            if min(parts) >= 0:
                total += (-1) ** k / math.prod(F(p) for p in parts)
        c[a, b] = total * math.sqrt(
            (j + 1) * F(h(j1 + j2 - j)) * F(h(j1 - j2 + j)) * F(h(-j1 + j2 + j)) / F(h(j1 + j2 + j) + 1) *
            F(h(j1 + m1)) * F(h(j1 - m1)) * F(h(j2 + m2)) * F(h(j2 - m2)) * F(h(j + m)) * F(h(j - m)))
    return c


def rotation(a, b, j):
    """The spin-j/2 matrix of the SU(2) element (a, b), from (ax + by)^p (-b*x + a*y)^q."""
    u = numpy.zeros((j + 1, j + 1), complex)
    for p in range(j + 1):
        poly = numpy.array([1.0 + 0j])
        for factor in [(b, a)] * p + [(a.conjugate(), -b.conjugate())] * (j - p):
            poly = numpy.convolve(poly, factor)
        u[:, p] = [poly[k] * math.sqrt(F(k) * F(j - k) / (F(p) * F(j - p))) for k in range(j + 1)]
    return u


def invariants(u, top):
    out = []
    for j1 in range(top + 1):
        for j2 in range(j1 + 1):
            for j in range(j1 - j2, min(top, j1 + j2) + 1, 2):
                if j < j1:
                    continue
                c = clebsch(j1, j2, j)
                z = numpy.zeros((j + 1, j + 1), complex)
                shift = (j1 + j2 - j) // 2
                for a, b in itertools.product(range(j1 + 1), range(j2 + 1)):
                    for p, q in itertools.product(range(j1 + 1), range(j2 + 1)):
                        r, s = a + b - shift, p + q - shift
                        if 0 <= r <= j and 0 <= s <= j:
                            z[r, s] += c[a, b] * c[p, q] * u[j1][a, p] * u[j2][b, q]
                out.append((numpy.conj(u[j]) * z).sum().real)
    return numpy.array(out)


def files(coeff, param):
    rows = [l.split('#')[0].split() for l in open(coeff, encoding='latin-1')]
    rows = [r for r in rows if r]
    n, k = map(int, rows[0])
    elements = {}
    for i in range(n):
        block = rows[1 + i * (k + 1):1 + (i + 1) * (k + 1)]
        elements[block[0][0]] = (float(block[0][1]), float(block[0][2]), numpy.array([float(r[0]) for r in block[1:]]))
    rows = [l.split('#')[0].split() for l in open(param, encoding='latin-1')]
    return elements, {r[0]: float(r[1]) for r in rows if r}


def neighbours(atoms, cell, reach):
    span = [range(-n, n + 1) for n in [int(reach / cell[k][k]) + 2 for k in range(3)]]
    for i, (e, x) in enumerate(atoms):
        near = []
        for f, y in atoms:
            for t in itertools.product(*span):
                d = numpy.array(y) - x + numpy.dot(t, cell)
                r = math.sqrt(d @ d)
                if 1e-9 < r < reach:
                    near.append((f, d, r))
        yield e, near


def snap(atoms, cell, coeff, param):
    elements, p = files(coeff, param)
    top = int(p['twojmax'])
    alone = invariants([numpy.eye(j + 1, dtype=complex) for j in range(top + 1)], top) if p.get('bzeroflag', 1) else 0
    reach = max(2 * e[0] for e in elements.values()) * p['rcutfac']
    energy = 0.0
    for e, near in neighbours(atoms, cell, reach):
        u = [numpy.eye(j + 1, dtype=complex) for j in range(top + 1)]
        for f, d, r in near:
            cut = p['rcutfac'] * (elements[e][0] + elements[f][0])
            if r >= cut:
                continue
            part = (r - p.get('rmin0', 0)) / (cut - p.get('rmin0', 0))
            z0 = r / math.tan(p.get('rfac0', 0.99363) * math.pi * part)
            size = math.hypot(r, z0)
            a, b = complex(z0, -d[2]) / size, complex(d[1], -d[0]) / size
            weight = elements[f][1] * 0.5 * (math.cos(math.pi * part) + 1)
            for j in range(top + 1):
                u[j] = u[j] + weight * rotation(a, b, j)
        c = elements[e][2]
        energy += c[0] + c[1:] @ (invariants(u, top) - alone)
    return energy


def zbl(atoms, cell, z, inner, outer):
    c, d = (0.18175, 0.50986, 0.28022, 0.02817), (3.19980, 0.94229, 0.40290, 0.20162)
    energy = 0.0
    for e, near in neighbours(atoms, cell, outer):
        for f, _, r in near:
            size = 0.46850 / (z[e] ** 0.23 + z[f] ** 0.23)

            def v(x):
                t = [ci * math.exp(-di * x / size) for ci, di in zip(c, d)]
                s0, s1, s2 = (sum(ti * (-di / size) ** n for ti, di in zip(t, d)) for n in range(3))
                k = 14.399645 * z[e] * z[f]
                return k * s0 / x, k * (s1 / x - s0 / x ** 2), k * (s2 / x - 2 * s1 / x ** 2 + 2 * s0 / x ** 3)
            w = outer - inner
            e0, e1, e2 = v(outer)
            a, b = (-3 * e1 + w * e2) / w ** 2, (2 * e1 - w * e2) / w ** 3
            shift = -e0 + w * e1 / 2 - w * w * e2 / 12
            t = max(0.0, r - inner)
            energy += (v(r)[0] + a / 3 * t ** 3 + b / 4 * t ** 4 + shift) / 2
    return energy
