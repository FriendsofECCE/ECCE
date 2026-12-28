"""Ions for a system built in ECCE: the job GROMACS Prepare gives `gmx genion`,
done on the client with the standard library only.  counts() follows genion's
arithmetic (checked against gmx in tests/lammps/ions_test.py); add() swaps
waters of a .gro for ions and rewrites [ molecules ] to match."""

import math
import random
import re

AVOGADRO = 6.02214076e23


class IonError(Exception):
    pass


def counts(qtot, volume_nm3, conc, pq, nq, neutral):
    """(n_pos, n_neg) as genion -conc CONC -pq PQ -nq NQ [-neutral] adds them:
    CONC mol/L of salt pairs in the box volume, then ions of the sign that
    cancels the rounded charge QTOT (the charge before the salt).  PQ and NQ are
    the ion charges (NQ negative)."""
    pos = neg = 0
    delta = 0
    if neutral:
        delta = int(qtot + 0.5) if qtot > 0 else int(qtot - 0.5)
    if conc > 0:
        pairs = int(math.floor(conc * volume_nm3 * AVOGADRO / 1e24 + 0.5))
        pos, neg = abs(pairs * nq), abs(pairs * pq)
        if neutral:
            delta += pos * pq + neg * nq
    if neutral:
        if delta < 0:
            pos += abs(int(delta / pq))
        else:
            neg += abs(int(delta / nq))
    return pos, neg


def left_over(qtot, n_pos, n_neg, pq, nq):
    """The charge of the system after adding the ions (not zero when the ion
    charge does not divide the system's)."""
    return qtot + n_pos * pq + n_neg * nq


def read_gro(text):
    """(title, residues, box line) of a .gro; a residue is
    [resnr, resname, [lines]]."""
    rows = text.splitlines()
    n = int(rows[1])
    atoms, res = rows[2:2 + n], []
    for line in atoms:
        key = (line[:5], line[5:10])
        if not res or res[-1][0] != key:
            res.append([key, line[5:10].strip(), []])
        res[-1][2].append(line)
    return rows[0], [[r[1], r[2]] for r in res], rows[2 + n]


def _box(line):
    v = [float(x) for x in line.split()]
    v += [0.0] * (9 - len(v))
    # columns are the box vectors: a = (v1, v4, v5), b = (v6, v2, v7), c = (v8, v9, v3)
    return [[v[0], v[5], v[7]], [v[3], v[1], v[8]], [v[4], v[6], v[2]]]


def _inv(m):
    (a, b, c), (d, e, f), (g, h, i) = m
    det = a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g)
    if abs(det) < 1e-12:
        raise IonError('the box of the structure has no volume')
    return [[(e * i - f * h) / det, (c * h - b * i) / det, (b * f - c * e) / det],
            [(f * g - d * i) / det, (a * i - c * g) / det, (c * d - a * f) / det],
            [(d * h - e * g) / det, (b * g - a * h) / det, (a * e - b * d) / det]], det


def volume(box_line):
    return abs(_inv(_box(box_line))[1])


def _xyz(line):
    return [float(line[20 + 8 * k:28 + 8 * k]) for k in range(3)]


class _Near:
    """Periodic images of points kept in cartesian bins of size RMIN, so that
    'is any point within RMIN of P' reads 27 bins, in any triclinic box."""

    def __init__(self, box_line, rmin):
        self.m = _box(box_line)
        self.inv = _inv(self.m)[0]
        self.rmin = rmin
        self.bins = {}
        self.reach = [rmin * math.sqrt(sum(x * x for x in row)) for row in self.inv]
        self.shifts = [range(-int(math.ceil(r)) - 1, int(math.ceil(r)) + 2) for r in self.reach]

    def frac(self, p):
        f = [sum(self.inv[r][k] * p[k] for k in range(3)) for r in range(3)]
        return [x - math.floor(x) for x in f]

    def cart(self, f):
        return [sum(self.m[r][k] * f[k] for k in range(3)) for r in range(3)]

    def key(self, p):
        return tuple(int(math.floor(x / self.rmin)) for x in p)

    def add(self, p):
        f = self.frac(p)
        for i in self.shifts[0]:
            if not -self.reach[0] <= f[0] + i < 1 + self.reach[0]:
                continue
            for j in self.shifts[1]:
                if not -self.reach[1] <= f[1] + j < 1 + self.reach[1]:
                    continue
                for k in self.shifts[2]:
                    if -self.reach[2] <= f[2] + k < 1 + self.reach[2]:
                        q = self.cart([f[0] + i, f[1] + j, f[2] + k])
                        self.bins.setdefault(self.key(q), []).append(q)

    def near(self, p):
        q = self.cart(self.frac(p))
        a, b, c = self.key(q)
        lim = self.rmin ** 2
        for i in (a - 1, a, a + 1):
            for j in (b - 1, b, b + 1):
                for k in (c - 1, c, c + 1):
                    for r in self.bins.get((i, j, k), ()):
                        if (r[0] - q[0]) ** 2 + (r[1] - q[1]) ** 2 + (r[2] - q[2]) ** 2 < lim:
                            return True
        return False


def add(gro, ions, rmin, seed=1, water='SOL', oxygen='OW'):
    """GRO text with waters swapped for ions.  IONS is [(molecule, atom name,
    count)]; each ion takes the place of the oxygen of a water at least RMIN nm
    from every atom that is not water and from the ions placed before it.  The
    result is ordered as GROMACS wants it: the other molecules, ions by kind,
    water last.  Returns (new text, [(molecule, residues)] of the new order)."""
    title, res, last = read_gro(gro)
    wanted = [(m, a) for m, a, n in ions for _ in range(n)]
    if not wanted:
        return gro, runs(res)
    candidates = [i for i, (name, lines) in enumerate(res)
                  if name == water and any(l[10:15].strip() == oxygen for l in lines)]
    near = _Near(last, rmin)
    for name, lines in res:
        if name != water:
            for l in lines:
                near.add(_xyz(l))
    rng = random.Random(seed)
    rng.shuffle(candidates)
    placed, taken = [], iter(wanted)
    nxt = next(taken, None)
    for i in candidates:
        if nxt is None:
            break
        o = next(l for l in res[i][1] if l[10:15].strip() == oxygen)
        p = _xyz(o)
        if near.near(p):
            continue
        near.add(p)
        placed.append((i, nxt, o))
        nxt = next(taken, None)
    if nxt is not None:
        raise IonError('only %d of the %d ions fit: too few waters lie at least %g nm (Minimum ion distance, RMIN) '
                       'from the mineral and from the ions already placed; make the distance smaller or the '
                       'water layer larger' % (len(placed), len(wanted), rmin))
    gone = {i for i, _, _ in placed}
    for _, (m, a), o in placed:
        res.append([m, ['%5d%-5.5s%5.5s%5d' % (0, m, a, 0) + o[20:]]])
    res = [r for i, r in enumerate(res) if i not in gone]
    first = {}
    for name, lines in res:
        if name != water and len(lines) == 1 and name != 'MIN':
            first.setdefault(name, len(first))
    def rank(r):
        name, lines = r
        return (2, 0) if name == water else (1, first[name]) if name in first else (0, 0)
    res.sort(key=rank)
    rows, n = [], 0
    for k, (name, lines) in enumerate(res, 1):
        for l in lines:
            n += 1
            rows.append('%5d' % (k % 100000) + l[5:15] + '%5d' % (n % 100000) + l[20:])
    return '\n'.join([title, str(len(rows))] + rows + [last]) + '\n', runs(res)


def runs(res):
    out = []
    for name, _ in res:
        if out and out[-1][0] == name:
            out[-1][1] += 1
        else:
            out.append([name, 1])
    return [tuple(r) for r in out]


def read_molecules(top):
    """[(name, count)] of the [ molecules ] section of a topology text."""
    out, on = [], False
    for line in top.splitlines():
        s = line.split(';')[0].strip()
        if s.startswith('['):
            on = s.strip('[] ').lower() == 'molecules'
        elif on and s:
            w = s.split()
            out.append((w[0], int(w[1])))
    return out


def rewrite_molecules(top, runs):
    """TOP with its [ molecules ] section replaced by RUNS (what add() returns)."""
    m = re.search(r'^\[ *molecules *\][^\n]*\n', top, re.M)
    if not m:
        raise IonError('the topology has no [ molecules ]')
    return top[:m.end()] + '; name  count\n' + ''.join('%-6s %d\n' % r for r in runs)
