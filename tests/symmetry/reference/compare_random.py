#!/usr/bin/env python3
"""Compare the C++ genmol and symops with the Fortran ones on random input.

The corpus has few atoms in general positions, where the order of the
operations decides the order of the generated atoms. Here every molecular
point group gets --cases random fragments: general positions, atoms on or near
the symmetry elements, atoms closer than the threshold, and partly complete
molecules. Atoms and operations are compared in order, tags included.
"""
import argparse
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import symref as S

GROUPS = ("C1 CS CI C2 C3 C4 C5 C6 C7 C8 D2 D3 D4 D5 D6 C2V C3V C4V C5V C6V "
          "C2H C3H C4H C5H C6H D2H D3H D4H D5H D6H D8H D2D D3D D4D D5D D6D "
          "S4 S6 S8 T TH TD O OH I IH").split()
TOL = 1e-6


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


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--fortran", required=True, help="directory of genmol and symops")
    ap.add_argument("--cpp", required=True, help="directory of genmol_cpp and symops_cpp")
    ap.add_argument("--cases", type=int, default=120, help="per group")
    ap.add_argument("--seed", type=int, default=1458)
    ap.add_argument("--show", type=int, default=3, help="failing inputs to print")
    a = ap.parse_args()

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
    return 1 if failures or bad_ops else 0


if __name__ == "__main__":
    sys.exit(main())
