#!/usr/bin/env python3
"""qm_align (#1495): orbitals of equal energy lie along the symmetry axes, the
same however the molecule is turned, and nothing else changes.

    align_test.py ECCE_QM_EXE [-v]

The reference run has ECCE_QM_RAW_ORBITALS set: the orbitals as the SCF left
them.  Coefficients are compared between two odd orientations after turning the
p functions back.
"""
import math, os, re, subprocess, sys, tempfile

VERBOSE = "-v" in sys.argv
fails = 0


def check(ok, what):
    global fails
    print("  %s %s" % ("ok  " if ok else "FAIL", what))
    fails += not ok


def rotation(axis, deg):
    n = math.sqrt(sum(a * a for a in axis))
    x, y, z = (a / n for a in axis)
    c, s = math.cos(math.radians(deg)), math.sin(math.radians(deg))
    t = 1 - c
    return [[t * x * x + c, t * x * y - s * z, t * x * z + s * y],
            [t * x * y + s * z, t * y * y + c, t * y * z - s * x],
            [t * x * z - s * y, t * y * z + s * x, t * z * z + c]]


def turn(R, v):
    return [sum(R[i][k] * v[k] for k in range(3)) for i in range(3)]


def back(R, v):
    return [sum(R[k][i] * v[k] for k in range(3)) for i in range(3)]


PLAIN = [[1, 0, 0], [0, 1, 0], [0, 0, 1]]
ODD1 = rotation((1, 2, 3), 37.3)
ODD2 = rotation((-2, 0.7, 1.1), 113.9)


class Run:
    def __init__(self, exe, atoms, head, R=PLAIN, raw=False, work=None, threads=None):
        deck = head + "geometry\n" + "".join(
            "%s %.10f %.10f %.10f\n" % ((a[0],) + tuple(turn(R, a[1:]))) for a in atoms) + "end\n"
        env = dict(os.environ)
        env.pop("ECCE_QM_RAW_ORBITALS", None)
        if raw:
            env["ECCE_QM_RAW_ORBITALS"] = "1"
        if threads:
            env["OMP_NUM_THREADS"] = str(threads)
        with tempfile.TemporaryDirectory() as tmp:
            path = os.path.join(tmp, "in.qm")
            open(path, "w").write(deck)
            p = subprocess.run([exe, path], capture_output=True, text=True, env=env, cwd=work or tmp)
        if p.returncode:
            sys.exit("ecce-qm failed: " + p.stderr[-500:])
        self.R, self.out = R, p.stdout
        self.energy = float(re.search(r"^energy_total\s+(\S+)", p.stdout, re.M).group(1))
        # (atom from 1, function); the output counts atoms from 0
        self.labels = []
        for l in self.block("ao_labels"):
            w = l.split()
            self.labels.append((int(re.match(r"\d+", w[1]).group()) + 1, w[-1].lower().lstrip("0123456789")))
        self.spins = {}
        for spin in ("restricted", "alpha", "beta"):
            orb = self.block("orbitals " + spin)
            if orb:
                rows = [l.split() for l in orb]
                self.spins[spin] = ([float(r[1]) for r in rows], [float(r[2]) for r in rows],
                                    [[float(x) for x in l.split()[1:]] for l in self.block("mo_coefficients " + spin)])

    def block(self, name):
        m = re.search(r"^begin %s(?:  #[^\n]*)?\n(.*?)^end " % re.escape(name), self.out, re.S | re.M)
        return m.group(1).splitlines() if m else []

    def main(self):
        return self.spins.get("restricted") or self.spins["alpha"]

    def density(self):
        n = len(self.labels)
        D = [[0.0] * n for _ in range(n)]
        for eps, occ, C in self.spins.values():
            for o, c in zip(occ, C):
                if o:
                    for i in range(n):
                        for j in range(n):
                            D[i][j] += o * c[i] * c[j]
        return D

    def turned_back(self, c):
        """s coefficients as they are, p vectors in the unturned frame, others left out."""
        out, i = [], 0
        while i < len(c):
            t = self.labels[i][1]
            if t == "px":
                out += back(self.R, c[i:i + 3])
                i += 3
            else:
                if t == "s":
                    out.append(c[i])
                i += 1
        return out


def sets(eps, occ, tol=1e-9):
    """Index lists of equal energy (the engine gives one set one energy)."""
    out, i = [], 0
    while i < len(eps):
        j = i + 1
        while j < len(eps) and abs(eps[j] - eps[j - 1]) < tol and occ[j] == occ[i]:
            j += 1
        if j - i > 1:
            out.append(list(range(i, j)))
        i = j
    return out


def same_physics(name, new, raw, tol=1e-6):
    check(abs(new.energy - raw.energy) < 1e-8, "%s: the energy is the same (%.1e Eh)" % (name, abs(new.energy - raw.energy)))
    D, E = new.density(), raw.density()
    d = max(abs(a - b) for x, y in zip(D, E) for a, b in zip(x, y))
    check(d < tol, "%s: the density matrix is the same (%.1e)" % (name, d))
    d = max(abs(a - b) for s in new.spins for a, b in zip(new.spins[s][0], raw.spins[s][0]))
    check(d < 2e-5, "%s: the orbital energies are the same (%.1e Eh)" % (name, d))


def turned_alike(name, a, b, nsets, tol=2e-4):
    """Every coefficient of every set, sign and order included."""
    ea, oa, Ca = a.main()
    eb, ob, Cb = b.main()
    s = sets(ea, oa)
    check(s == sets(eb, ob) and len(s) >= nsets, "%s: %d sets in both orientations" % (name, len(s)))
    worst = 0
    for i in (i for g in s for i in g):
        d = max(abs(x - y) for x, y in zip(a.turned_back(Ca[i]), b.turned_back(Cb[i])))
        worst = max(worst, d)
        if VERBOSE and d > tol:
            print("    orbital", i + 1, "%.6f" % ea[i], "%.1e" % d)
    check(worst < tol, "%s: the same coefficients in both orientations (%.1e)" % (name, worst))


def s_of(run, c, atom):
    """The outer s coefficient of an atom (counted from 1)."""
    k = [i for i, l in enumerate(run.labels) if l == (atom, "s")]
    return c[k[-1]]


def ring(sym, r, n, start=0):
    return [(sym, r * math.cos(math.radians(start + 360 * k / n)), r * math.sin(math.radians(start + 360 * k / n)), 0.0)
            for k in range(n)]


q = 1.0889 / math.sqrt(3)
METHANE = [("C", 0, 0, 0), ("H", q, q, q), ("H", -q, -q, q), ("H", q, -q, -q), ("H", -q, q, -q)]
BENZENE = ring("C", 1.3916, 6) + ring("H", 2.4714, 6)
NITROGEN = [("N", 0, 0, 0), ("N", 0, 0, 1.0977)]
DIOXIDE = [("C", 0, 0, 0), ("O", 0, 0, 1.1621), ("O", 0, 0, -1.1621)]
AMMONIA = [("N", 0, 0, 0.1173)] + [(s, x, y, -0.2737) for s, x, y, _ in ring("H", 0.9377, 3)]
OCTAHEDRON = lambda m, l, r: [(m, 0, 0, 0)] + [(l, r * x, r * y, r * z) for x, y, z in
                                               ((1, 0, 0), (0, 1, 0), (0, 0, 1), (-1, 0, 0), (0, -1, 0), (0, 0, -1))]
B3 = "method b3lyp\nbasis 6-31G*\n"
HF = "method hf\nbasis 6-31G\n"


def methane(exe):
    base = Run(exe, METHANE, B3)
    same_physics("methane", base, Run(exe, METHANE, B3, raw=True))
    a, b = (Run(exe, METHANE, B3, R) for R in (ODD1, ODD2))
    same_physics("methane, turned", a, Run(exe, METHANE, B3, ODD1, raw=True))
    turned_alike("methane", a, b, 2)
    for run, what in ((base, "on the axes"), (a, "turned")):
        eps, occ, C = run.main()
        rows = [[s_of(run, C[i], h) for h in (2, 3, 4, 5)] for i in (2, 3, 4)]
        if VERBOSE:
            print("   ", rows)
        size = abs(rows[0][0])
        check(all(abs(abs(x) - size) < 1e-4 for r in rows for x in r) and size > 0.1 and
              sorted(sum(x > 0 for x in r) for r in rows) == [2, 2, 2],
              "methane %s: each t2 orbital has two hydrogens of each sign, all of one size (%.3f)" % (what, size))


def benzene(exe):
    a, b = (Run(exe, BENZENE, HF, R) for R in (ODD1, ODD2))
    same_physics("benzene, turned", a, Run(exe, BENZENE, HF, ODD1, raw=True))
    turned_alike("benzene", a, b, 10)
    flat = Run(exe, BENZENE, HF)
    eps, occ, C = flat.main()
    pz = [i for i, l in enumerate(flat.labels) if l[1] == "pz" and l[0] <= 6]
    outer = [pz[k] for k in range(1, len(pz), len(pz) // 6)]
    pi = [c for c in C if sum(abs(c[i]) for i in pz) > 0.5 and abs(sum(c[i] ** 2 for i in range(len(c)) if i not in pz)) < 0.2]
    e1g, e2u = pi[1:3], pi[3:5]
    for name, pair in (("e1g", e1g), ("e2u", e2u)):
        n = sorted(sum(abs(c[i]) < 1e-3 * max(abs(x) for x in c) for i in outer) for c in pair)
        check(n == [0, 2], "benzene %s: one orbital has its node through two atoms, one through bonds %s" % (name, n))


def linear(exe):
    for name, atoms in (("N2", NITROGEN), ("CO2", DIOXIDE)):
        base = Run(exe, atoms, HF)
        same_physics(name, base, Run(exe, atoms, HF, raw=True))
        a = Run(exe, atoms, HF, ODD1)
        same_physics(name + ", turned", a, Run(exe, atoms, HF, ODD1, raw=True))
        eps, occ, C = base.main()
        lab = [l[1] for l in base.labels]
        good = [{lab[i] for i in range(len(lab)) if abs(C[m][i]) > 1e-6} for g in sets(eps, occ) for m in g]
        check(good and all(x == [{"px"}, {"py"}][i % 2] for i, x in enumerate(good)), "%s: every pair is pi_x, pi_y" % name)
        eps, occ, C = a.main()
        good = True
        axis = turn(ODD1, (0, 0, 1))
        for g in sets(eps, occ):
            v = []
            for m in g:
                k = next(i for i, x in enumerate(lab) if x == "px" and max(abs(t) for t in C[m][i:i + 3]) > 0.1)
                v.append(C[m][k:k + 3])
            good &= abs(sum(x * y for x, y in zip(*v))) < 1e-5 and all(abs(sum(x * y for x, y in zip(w, axis))) < 1e-5 for w in v)
        check(good, "%s, turned: the pairs are at right angles to each other and to the axis" % name)


def ammonia(exe):
    a, b = (Run(exe, AMMONIA, HF, R) for R in (ODD1, ODD2))
    same_physics("ammonia, turned", a, Run(exe, AMMONIA, HF, ODD1, raw=True))
    turned_alike("ammonia", a, b, 3)
    eps, occ, C = a.main()
    x, y = ([s_of(a, C[i], h) for h in (2, 3, 4)] for i in (2, 3))
    check(abs(y[0]) < 1e-4 and abs(y[1] + y[2]) < 1e-4 and abs(x[1] - x[2]) < 1e-4 and abs(x[0] + 2 * x[1]) < 2e-3 * abs(x[0]) + 1e-3,
          "ammonia: e is 2,-1,-1 and 0,1,-1 on the hydrogens")


def octahedron(exe):
    head = "method hf\nbasis def2-SVP\ncharge -2\n"
    atoms = OCTAHEDRON("Ti", "F", 1.86)
    base = Run(exe, atoms, head)
    same_physics("[TiF6]2-", base, Run(exe, atoms, head, raw=True))
    a, b = (Run(exe, atoms, head, R) for R in (ODD1, ODD2))
    turned_alike("[TiF6]2-", a, b, 10)
    eps, occ, C = base.main()
    d = [i for i, l in enumerate(base.labels) if l[0] == 1 and l[1][0] == "d"]
    kinds = []
    for g in sets(eps, occ):
        for m in g:
            big = {base.labels[i][1] for i in d if abs(C[m][i]) > 1e-4}
            if big and max(abs(C[m][i]) for i in d) > 0.02:
                kinds.append((len(g), sorted(big)))
    if VERBOSE:
        print("   ", kinds)
    check(len(kinds) >= 10 and all(len(k) == 1 for _, k in kinds),
          "[TiF6]2-: every t2g and eg orbital holds one d function (%d orbitals)" % len(kinds))
    check({k[0] for n, k in kinds if n == 2}.isdisjoint({k[0] for n, k in kinds if n == 3}), "[TiF6]2-: t2g and eg hold different ones")
    sf6 = OCTAHEDRON("S", "F", 1.56)
    a, b = (Run(exe, sf6, "method hf\nbasis STO-3G\n", R) for R in (ODD1, ODD2))
    turned_alike("SF6", a, b, 6)


def open_shell(exe):
    # O2: pi* half filled, ROHF and UHF; NO: one electron in pi*, no set to turn.
    o2 = [("O", 0, 0, 0), ("O", 0, 0, 1.2075)]
    for ref in ("rohf", "uhf"):
        head = "method %s\nbasis 6-31G\nmultiplicity 3\n" % ref
        run = Run(exe, o2, head)
        same_physics("O2 " + ref, run, Run(exe, o2, head, raw=True))
        for eps, occ, C in run.spins.values():
            check(all(occ[i] == occ[g[0]] for g in sets(eps, occ) for i in g) and len(sets(eps, occ)) >= 4,
                  "O2 %s: %d sets, none across occupations" % (ref, len(sets(eps, occ))))
    no = [("N", 0, 0, 0), ("O", 0, 0, 1.15)]
    head = "method uhf\nbasis 6-31G\nmultiplicity 2\n"
    # With more threads the electron ends in another direction in every run.
    same_physics("NO", Run(exe, no, head, ODD1, threads=1), Run(exe, no, head, ODD1, raw=True, threads=1))


def used_afterwards(exe):
    states = lambda r: [[float(x) for x in l.split()[2:3]] for l in r.block("excited_states")]
    head = HF + "excited_states 4\nlocalize true\n"
    for name, atoms in (("benzene", BENZENE), ("ammonia", AMMONIA)):
        new, raw = Run(exe, atoms, head, ODD1), Run(exe, atoms, head, ODD1, raw=True)
        a, b = states(new), states(raw)
        d = max(abs(x[0] - y[0]) for x, y in zip(a, b)) if a and len(a) == len(b) else 1
        check(d < 2e-6, "%s: the same excitation energies (%.1e Eh)" % (name, d))
        loc = lambda r: sorted(float(l.split()[1]) for l in r.block("localised_orbitals restricted"))
        a, b = loc(new), loc(raw)
        d = max(abs(x - y) for x, y in zip(a, b)) if a and len(a) == len(b) else 1
        print("    %s: localised orbital energies differ by %.1e Eh" % (name, d))
        if name == "ammonia":
            check(d < 1e-5, "ammonia: the same localised orbitals")
    # Restart from stored orbitals: the same set again.
    with tempfile.TemporaryDirectory() as work:
        one = Run(exe, METHANE, B3 + "write_orbitals a.qmorb\n", ODD1, work=work)
        two = Run(exe, METHANE, B3 + "read_orbitals a.qmorb\n", ODD1, work=work)
    d = max(abs(x - y) for i in (2, 3, 4) for x, y in zip(one.main()[2][i], two.main()[2][i]))
    check(abs(one.energy - two.energy) < 1e-8 and d < 2e-4, "restart: the same energy and orbitals (%.1e)" % d)
    # The hole of the improved virtuals is one member of the HOMO set.
    a, b = (Run(exe, BENZENE, HF + "virtuals ivo\n", R) for R in (ODD1, ODD2))
    d = max(abs(x - y) for x, y in zip(a.main()[0], b.main()[0]))
    check(d < 2e-5, "benzene: improved virtual orbitals do not depend on the orientation (%.1e Eh)" % d)


def main():
    only = [a for a in sys.argv[2:] if not a.startswith("-")]
    for f in (methane, benzene, linear, ammonia, octahedron, open_shell, used_afterwards):
        if not only or f.__name__ in only:
            print(f.__name__, flush=True)
            f(os.path.abspath(sys.argv[1]))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
