#!/usr/bin/env python3
"""Compare the C++ symmetry helpers with the Fortran ones on random input.

The corpus has few atoms in general positions, where the order of the
operations decides the order of the generated atoms. Here every molecular
point group gets --cases random fragments: general positions, atoms on or near
the symmetry elements, atoms closer than the threshold, and partly complete
molecules. Atoms and operations are compared in order, tags included.

For autosym each group gets --cases whole molecules, turned and shifted at
random, a third of them distorted, and linear ones and single atoms besides.
The group and the coordinates of every atom must agree. The undistorted ones
also go through Find, Clean, irreducible fragment and Generate in both
versions: same atoms, and the C++ may change no distance that the Fortran keeps.
getfrag is the Fortran one in both, as in ECCE; it chooses among equivalent
atoms by the last digit of their coordinates, so the order is not compared.

One difference is wanted: when three equal moments of inertia give no axes, the
Fortran answers C1 and leaves two atoms moved outwards by 1 %, from its search.
The C++ must then give a cubic group that holds, or C1 with the molecule
unchanged, and C1 is an error for an undistorted cubic molecule. An icosahedral
one is TH or T in both versions.

The other wanted one: for some molecules, most of them cubic, the Fortran names a
group whose operations do not map the molecule onto itself, and its Clean moves
atoms by up to an Angstrom (#1475). holds() finds these. The C++ must then give a
group that does hold, for the same rigid molecule, and Clean and Generate must
keep the atoms.

The third: the Fortran's group may be too small, or have the name D1D that no
table knows (#1478). The C++ may give a larger one that holds, checked in the same
way, and must give an undistorted molecule at least the group it was made with.
Every other answer must be the Fortran's.
"""
import argparse
import math
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import symref as S

GROUPS = ("C1 CS CI C2 C3 C4 C5 C6 C7 C8 D2 D3 D4 D5 D6 C2V C3V C4V C5V C6V "
          "C2H C3H C4H C5H C6H D2H D3H D4H D5H D6H D8H D2D D3D D4D D5D D6D "
          "S4 S6 S8 T TH TD O OH I IH").split()
CUBIC = {"T": 12, "TH": 24, "TD": 24, "O": 24, "OH": 48, "I": 60, "IH": 120}
LEAST = dict(CUBIC)   # order of the group to find, at least
MASS = {1: 1.007825, 6: 12.0, 8: 15.99491, 26: 55.9349}
TOL = 1e-6
ALLOWED = 3.0   # mismatch in thresholds, allowedMismatch of autosym.cpp


def program(directory, name):
    for suffix in ("", ".exe"):
        path = os.path.join(directory, name + suffix)
        if os.path.isfile(path):
            return path
    raise SystemExit("no %s in %s" % (name, directory))


def run(exe, text="", args=()):
    import subprocess
    p = subprocess.run([exe] + list(args), input=text, stdout=subprocess.PIPE,
                       stderr=subprocess.DEVNULL, universal_newlines=True)
    return p.returncode, p.stdout


def operations(directory, name, group):
    rc, out = run(program(directory, name), args=[group])
    if rc:
        raise SystemExit("%s %s: status %d" % (name, group, rc))
    return S.parse_output("symops", out)["ops"]


def apply(op, xyz):
    return [sum(op[r][k] * xyz[k] for k in range(3)) for r in range(3)]


def fragment(rng, ops, threshold):
    """Random atoms as [tag, charge, xyz]."""
    atoms = []
    for i in range(rng.randint(1, 5)):
        tag, z = rng.choice((("C", 6), ("H", 1), ("O", 8)))
        xyz = [rng.uniform(-3, 3) for _ in range(3)]
        kind = rng.random()
        if kind < 0.35:    # on or near a symmetry element
            image = apply(rng.choice(ops), xyz)
            xyz = [(a + b) / 2 for a, b in zip(xyz, image)]
            if rng.random() < 0.5:
                xyz = [a + rng.uniform(-3, 3) * threshold for a in xyz]
        elif kind < 0.45:  # on a coordinate axis or plane
            for axis in rng.sample(range(3), rng.randint(1, 2)):
                xyz[axis] = rng.choice((0.0, rng.uniform(-3, 3) * threshold))
        elif kind < 0.65 and atoms:  # an image of an earlier atom, or near one
            source = rng.choice(atoms)
            tag, z = source[:2]
            xyz = apply(rng.choice(ops), source[2])
            if rng.random() < 0.5:
                xyz = [a + rng.uniform(-3, 3) * threshold for a in xyz]
        atoms.append([tag + str(i + 1), z, xyz])
    return atoms


def compare(want, got):
    if want[0] != got[0]:
        return "status %d and %d" % (want[0], got[0])
    if want[0]:
        return ""
    w = S.parse_output("genmol", want[1])["atoms"]
    g = S.parse_output("genmol", got[1])["atoms"]
    if len(w) != len(g):
        return "%d and %d atoms" % (len(w), len(g))
    for a, b in zip(w, g):
        if a[0] != b[0] or any(abs(p - q) > TOL for p, q in zip(a[1], b[1])):
            return "order, tags or coordinates"
    return ""


def holds(ops, atoms, xyz, threshold):
    """Whether every operation takes each atom to a like atom."""
    limit = ALLOWED * threshold
    for op in ops:
        for (_, z, _), p in zip(atoms, xyz):
            image = apply(op, p)
            if not any(y == z and not math.dist(image, q) > limit
                       for (_, y, _), q in zip(atoms, xyz)):
                return False
    return True


def group_size(group, table):
    """The number of operations; for names without a table from the name."""
    if group in table:
        return len(table[group])
    if group == "D1D":
        return 0
    digits = "".join(c for c in group if c.isdigit())
    n = int(digits) if digits else 12
    return n * (2 if group[0] == "D" else 1) * (2 if group[1 + len(digits):].strip() else 1)


def has_axes(atoms):
    """Whether there is a main axis to find: not linear, moments not all equal."""
    total = sum(MASS[z] for _, z, _ in atoms)
    centre = [sum(MASS[z] * p[i] for _, z, p in atoms) / total for i in range(3)]
    xyz = [[p[i] - centre[i] for i in range(3)] for _, _, p in atoms]
    far = max(xyz, key=lambda p: math.hypot(*p))
    if all(math.hypot(p[1] * far[2] - p[2] * far[1], p[2] * far[0] - p[0] * far[2],
                      p[0] * far[1] - p[1] * far[0]) < 0.1 for p in xyz):
        return False
    m = [[sum(MASS[a[1]] * p[i] * p[j] for a, p in zip(atoms, xyz)) for j in range(3)]
         for i in range(3)]
    mean = sum(m[i][i] for i in range(3)) / 3
    return any(abs(m[i][j] - (mean if i == j else 0)) > 1e-3 * mean
               for i in range(3) for j in range(3))


def turned(rng, atoms):
    """The atoms under a random proper rotation and a shift."""
    q = [rng.gauss(0, 1) for _ in range(4)]
    n = math.sqrt(sum(v * v for v in q))
    w, x, y, z = (v / n for v in q)
    m = [[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
         [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
         [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]]
    shift = [rng.uniform(-5, 5) for _ in range(3)]
    return [[t, c, [v + s for v, s in zip(apply(m, xyz), shift)]]
            for t, c, xyz in atoms]


def molecule(rng, ops):
    """A complete molecule: the images of 1 to 3 atoms, 0.3 A or more apart."""
    while True:
        atoms = []
        for i in range(rng.randint(1, 3)):
            tag, z = rng.choice((("C", 6), ("H", 1), ("O", 8), ("Fe", 26)))
            xyz = [rng.uniform(-3, 3) for _ in range(3)]
            for _ in range(rng.choice((0, 1, 1, 2))):
                xyz = [(a + b) / 2 for a, b in zip(xyz, apply(rng.choice(ops), xyz))]
            for op in ops:
                image = apply(op, xyz)
                if all(math.dist(image, a[2]) > 1e-6 for a in atoms):
                    atoms.append([tag, z, image])
        if all(math.dist(a[2], b[2]) > 0.3
               for i, a in enumerate(atoms) for b in atoms[:i]):
            rng.shuffle(atoms)
            return [[t + str(i + 1), z, xyz] for i, (t, z, xyz) in enumerate(atoms)]


def linear(rng):
    half = [[rng.choice((1, 6, 8)), rng.uniform(0.5, 1) + i] for i in range(rng.randint(1, 3))]
    line = half + [[z, -d] for z, d in half] if rng.random() < 0.5 else half
    return [["X%d" % (i + 1), z, [0.0, 0.0, d]] for i, (z, d) in enumerate(line)]


def deck(atoms, threshold, group=None, tags=True):
    head = "%d\n%G\n" % (len(atoms), threshold)
    if group is not None:
        head += "%-8s\n" % group
    return head + "".join(
        ("%-16s\n%d " % (t, z) if tags else "") + "%.17G %.17G %.17G\n" % tuple(xyz)
        for t, z, xyz in atoms)


def farthest(a, b):
    return max(abs(p - q) for u, v in zip(a, b) for p, q in zip(u, v))


def stretch(before, after):
    """The largest change of an interatomic distance."""
    return max([abs(math.dist(before[i], before[j]) - math.dist(after[i], after[j]))
                for i in range(len(before)) for j in range(i)] or [0.0])


def same_atoms(a, b):
    """The same elements in the same places, in any order."""
    left = [(t.rstrip("0123456789"), p) for t, p in b]
    for t, p in a:
        hit = [q for q in left if q[0] == t.rstrip("0123456789")
               and farthest([p], [q[1]]) <= TOL]
        if not hit:
            return False
        left.remove(hit[0])
    return not left


def chain(a, atoms, group, xyz, suffix, directory):
    """Clean, irreducible fragment and Generate after a Find: atoms or None."""
    now = [[t, z, p] for (t, z, _), p in zip(atoms, xyz)]
    rc, out = run(program(directory, "cleansym" + suffix),
                  deck(now, 0.01, group, tags=False))
    if rc:
        return None   # a group without operations, such as D1D
    now = [[t, z, p] for (t, z, _), p in zip(now, S.parse_output("cleansym", out)["xyz"])]
    clean = [p for _, _, p in now]
    # The Fortran getfrag has no table for D7H, D8D and the like.
    getfrag = (program(a.fortran, "getfrag") if group in GROUPS
               else program(a.cpp, "getfrag_cpp"))
    rc, out = run(getfrag, deck(now, 0.01, group))
    if rc:
        return None
    kept = [now[i - 1] for i in S.parse_output("getfrag", out)["idx"]]
    rc, out = run(program(directory, "genmol" + suffix), deck(kept, 0.01, group))
    if rc:
        return None
    return clean, S.parse_output("genmol", out)["atoms"]


def irreducible_deck(rng, ops, case):
    """Input of getfrag: (atoms, threshold). Tags are element symbols, as ECCE
    writes them, so equivalent atoms can only be told apart by their places."""
    threshold = rng.choice((0.01, 0.01, 0.001, 0.05, 0.1))
    if case % 4 == 3:
        atoms = fragment(rng, ops, threshold)
    else:
        atoms = molecule(rng, ops)
        if case % 4 == 1:    # distorted, up to beyond the threshold
            size = rng.choice((1e-12, 0.1, 0.5, 1.0, 2.0)) * threshold
            atoms = [[t, z, [v + rng.uniform(-size, size) for v in p]] for t, z, p in atoms]
        elif case % 4 == 2:  # as read from a file: many equal distances
            digits = rng.choice((2, 3, 4, 6))
            atoms = [[t, z, [round(v, digits) for v in p]] for t, z, p in atoms]
    return [[t.rstrip("0123456789"), z, p] for t, z, p in atoms], threshold


def compare_getfrag(a, rng):
    """The kept atoms, in order, in every group the Fortran has."""
    bad, total, reduced = {}, 0, 0
    for group in GROUPS:
        ops = operations(a.fortran, "symops", group)
        for case in range(a.cases):
            atoms, threshold = irreducible_deck(rng, ops, case)
            text = deck(atoms, threshold, group)
            want = run(program(a.fortran, "getfrag"), text)
            got = run(program(a.cpp, "getfrag_cpp"), text)
            total += 1
            reduced += want[0] == 0 and int(want[1].split()[0]) < len(atoms)
            if want[0] != got[0] or want[1].split() != got[1].split():
                bad[group] = bad.get(group, 0) + 1
                if sum(bad.values()) <= a.show:
                    print("getfrag %s: %s and %s\n%s" % (
                        group, want[1].split(), got[1].split(), text))
    print("getfrag: %d cases, %d of them reduced, %d differ %s" % (
        total, reduced, sum(bad.values()), bad or ""))
    return sum(bad.values())


def compare_autosym(a, rng):
    total, bad, bad_chain, chains, moved, found = 0, {}, {}, 0, 0, set()
    larger, repaired, table = {}, {}, {g: operations(a.fortran, "symops", g) for g in GROUPS}
    for name in GROUPS + ["linear", "atom"]:
        ops = table.get(name)
        for case in range(a.cases):
            if name == "atom":
                atoms = [["X1", rng.randint(1, 103), [0.0, 0.0, 0.0]]]
            else:
                atoms = molecule(rng, ops) if ops else linear(rng)
            atoms = turned(rng, atoms)
            threshold, exact = 0.01, case % 3 != 2
            if not exact:
                threshold = rng.choice((0.01, 0.01, 0.001, 0.05, 0.1))
                size = rng.choice((0.0, 0.001, 0.003, 0.01, 0.03))
                atoms = [[t, z, [v + rng.uniform(-size, size) for v in xyz]]
                         for t, z, xyz in atoms]
            text = deck(atoms, threshold)
            want = run(program(a.fortran, "autosym"), text)
            got = run(program(a.cpp, "autosym_cpp"), text)
            total += 1
            why, wrong, grown = "", False, False
            before = [xyz for _, _, xyz in atoms]
            if want[0] != got[0]:
                why = "status %d and %d" % (want[0], got[0])
            elif not want[0]:
                w, g = S.parse_output("autosym", want[1]), S.parse_output("autosym", got[1])
                found.add(w["group"])
                # A name without a table, such as C8V, cannot be checked.
                wrong = not holds(table.get(w["group"], []), atoms, w["xyz"], threshold)
                shifted = w["group"] == "C1" and stretch(before, w["xyz"]) > 1e-3
                moved += shifted
                # Fortran's C1 replaced by a cubic group: checked as a wrong group
                wrong = wrong or (shifted and g["group"] in CUBIC)
                grown = not wrong and group_size(g["group"], table) > group_size(w["group"], table)
                # A small planar C7 is D7h, which has no table.
                if exact and len(atoms) > 1 and (
                        CUBIC.get(g["group"], 0) < LEAST.get(name, 0) or
                        ops and name not in LEAST and name != "C7" and has_axes(atoms)
                        and group_size(g["group"], table) < group_size(name, table)):
                    why = "exact %s found as %s" % (name, g["group"])
                elif wrong or grown:
                    key = "%s->%s" % (w["group"], g["group"])
                    count = larger if grown else repaired
                    count[key] = count.get(key, 0) + 1
                    if not holds(table.get(g["group"], []), atoms, g["xyz"], threshold):
                        why = "%s: operations do not hold" % key
                    elif stretch(before, g["xyz"]) > TOL:
                        why = "%s: distances change" % key
                elif g["group"] not in (w["group"], w["group"].replace(" ", "10")):
                    # The Fortran leaves out the 10 of a tenfold axis.
                    why = "%s and %s" % (w["group"], g["group"])
                elif shifted:
                    if stretch(before, g["xyz"]) > TOL:
                        why = "C1: both change the distances"
                elif g["group"].strip() not in GROUPS and " " not in g["group"].strip():
                    # Placed anew (D7H): the frame is point_groups_test's.
                    if stretch(before, g["xyz"]) > TOL:
                        why = "%s: distances change" % g["group"]
                elif not farthest(w["xyz"], g["xyz"]) <= TOL:
                    why = "%s: coordinates differ by %.2g" % (
                        w["group"], farthest(w["xyz"], g["xyz"]))
            if why:
                bad.setdefault(name, []).append(why)
                if len(bad) <= a.show:
                    print("%s: %s\n%s" % (name, why, text))
                continue
            if want[0] or not (exact or grown):
                continue
            # The Fortran chain knows the 46 groups only.
            if wrong or grown or (g["group"] not in GROUPS and any(
                    ch.isdigit() for ch in g["group"]) and g["group"] != "D1D"):
                c = chain(a, atoms, g["group"], g["xyz"], "_cpp", a.cpp)
                chains += 1
                if c is None:
                    why = "%s: the chain fails" % g["group"]
                elif farthest(g["xyz"], c[0]) > ALLOWED * threshold:
                    why = "%s: Clean moves atoms" % g["group"]
                elif len(c[1]) != len(atoms):
                    why = "%s: %d atoms become %d" % (g["group"], len(atoms), len(c[1]))
                if why:
                    bad_chain.setdefault(name, []).append(why)
                continue
            start = w if stretch(before, w["xyz"]) < 1e-3 else g
            f = chain(a, atoms, w["group"], start["xyz"], "", a.fortran)
            c = chain(a, atoms, g["group"], g["xyz"], "_cpp", a.cpp)
            if f is None and c is None:
                continue
            chains += 1
            if f is None or c is None:
                why = "one of the chains fails"
            elif farthest(f[0], c[0]) > TOL or not same_atoms(f[1], c[1]):
                why = "%s: the chains differ" % w["group"]
            elif stretch(before, c[0]) > stretch(before, f[0]) + TOL:
                why = "%s: distances change" % g["group"]
            if why:
                bad_chain.setdefault(name, []).append(why)
    differ, broken = sum(map(len, bad.values())), sum(map(len, bad_chain.values()))
    print("autosym: %d molecules, %d differ %s" % (total, differ, bad or ""))
    print("  C1 with two atoms moved by the Fortran: %d" % moved)
    print("  groups found: %s" % " ".join(sorted(found)))
    print("Find, Clean, Generate: %d molecules, %d wrong %s" % (chains, broken, bad_chain or ""))
    print("  the Fortran's group does not hold, replaced: %d %s" % (
        sum(repaired.values()), repaired or ""))
    print("  a larger group than the Fortran's: %d %s" % (sum(larger.values()), larger or ""))
    return differ + broken


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--fortran", required=True, help="directory of the Fortran programs")
    ap.add_argument("--cpp", required=True, help="directory of the *_cpp programs")
    ap.add_argument("--cases", type=int, default=120, help="per group")
    ap.add_argument("--seed", type=int, default=1458)
    ap.add_argument("--only-getfrag", action="store_true")
    ap.add_argument("--show", type=int, default=3, help="failing inputs to print")
    a = ap.parse_args()

    # A generator of its own, so that the cases of the others stay the same.
    kept = compare_getfrag(a, random.Random(a.seed + 1))
    if a.only_getfrag:
        return 1 if kept else 0
    rng = random.Random(a.seed)
    failures, bad_ops, reasons, shown = {}, [], {}, 0
    for group in GROUPS:
        ops = operations(a.fortran, "symops", group)
        cpp = operations(a.cpp, "symops_cpp", group)
        if len(ops) != len(cpp) or any(
                abs(p - q) > 1e-9 for m, n in zip(ops, cpp)
                for r, s in zip(m, n) for p, q in zip(r, s)):
            bad_ops.append(group)
        for _ in range(a.cases):
            threshold = rng.choice((0.01, 0.01, 0.001, 0.05, 0.1))
            atoms = fragment(rng, ops, threshold)
            text = "%d\n%G\n%s\n" % (len(atoms), threshold, group) + "".join(
                "%-16s\n%d %.17G %.17G %.17G\n" % (t, z, *xyz) for t, z, xyz in atoms)
            why = compare(run(program(a.fortran, "genmol"), text),
                          run(program(a.cpp, "genmol_cpp"), text))
            if why:
                failures[group] = failures.get(group, 0) + 1
                kind = "atom count" if why.endswith("atoms") else why
                reasons[kind] = reasons.get(kind, 0) + 1
                if shown < a.show:
                    shown += 1
                    print("%s: %s\n%s" % (group, why, text))
    print("symops: %d groups, %d differ %s" % (len(GROUPS), len(bad_ops), " ".join(bad_ops)))
    print("genmol: %d cases in %d groups, %d differ in %d groups %s %s" % (
        a.cases * len(GROUPS), len(GROUPS), sum(failures.values()), len(failures),
        failures or "", reasons or ""))
    wrong = compare_autosym(a, rng)
    return 1 if failures or bad_ops or wrong or kept else 0


if __name__ == "__main__":
    sys.exit(main())
