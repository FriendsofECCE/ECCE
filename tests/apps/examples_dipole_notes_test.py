#!/usr/bin/env python3
"""What a shipped note says about a dipole moment agrees with the stored one.

    tests/apps/examples_dipole_notes_test.py

For every stored calculation under data/client/examples with Props/DIPOLE,
the annotation in its .ecce-meta is read for three kinds of statement and
checked against DIPOLE and the last GEOMTRACE frame (else chemsys.mvm):

- "<element> at the negative end", "negative end at <element>": the atoms of
  that element lie on the negative side (DIPOLE points from - to +, the
  direction the Dipole Moment panel draws its arrow in);
- "pointing ... towards <element>": the arrow's head is at that element, so
  it lies on the positive side;
- "the largest / the most ionic of the ... polar diatomics of the topic": the
  largest |mu|, or the largest mu / (e d), of the diatomics with a dipole in
  the same folder.

Data only: no install.
"""
import glob
import math
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..", "..", "data", "client", "examples")
ELEMENTS = {"hydrogen": "H", "lithium": "Li", "boron": "B", "carbon": "C",
            "nitrogen": "N", "oxygen": "O", "fluorine": "F", "sodium": "Na",
            "sulfur": "S", "chlorine": "Cl", "bromine": "Br"}
E_ANGSTROM_IN_DEBYE = 4.80320


def numbers(text):
    return [float(v) for v in re.sub(r"<[^>]*>", " ", text).split()
            if re.fullmatch(r"-?[0-9.]+([eE][-+]?[0-9]+)?", v)]


def atoms(calc):
    """[(element, (x, y, z))] of the structure the properties belong to."""
    trace = os.path.join(calc, "Props", "GEOMTRACE")
    if os.path.exists(trace):
        text = open(trace).read()
        labels = re.search(r'rowLabels="([^"]*)"', text).group(1).split()
        step = re.findall(r"<step[^>]*>(.*?)</step>", text, re.S)[-1]
        xyz = [float(v) for v in step.split()]
        return [(l.split("-", 1)[-1], tuple(xyz[3 * i:3 * i + 3]))
                for i, l in enumerate(labels)]
    text = open(os.path.join(calc, "Parameters", "chemsys.mvm")).read()
    n = int(re.search(r"num_atoms:\s*(\d+)", text).group(1))
    rows = text.split("atom_list:", 1)[1].splitlines()[1:n + 1]
    return [(r.split()[0], tuple(float(v) for v in r.split()[1:4])) for r in rows]


def annotation(calc):
    for line in open(os.path.join(calc, ".ecce-meta"), encoding="utf-8"):
        f = line.rstrip("\n").split("\t")
        if len(f) >= 4 and f[1].endswith("ecce:annotation"):
            return f[3]
    return ""


def side(calc_atoms, mu, symbol):
    """+1 or -1 for every atom of the element along mu, from the centre."""
    centre = [sum(a[1][k] for a in calc_atoms) / len(calc_atoms) for k in range(3)]
    return {1 if sum((xyz[k] - centre[k]) * mu[k] for k in range(3)) > 0 else -1
            for el, xyz in calc_atoms if el == symbol}


def main():
    failures, checked = [], 0
    calcs = {}
    for dipole in sorted(glob.glob(os.path.join(ROOT, "**", "stored", "*", "Props",
                                                "DIPOLE"), recursive=True)):
        calc = os.path.dirname(os.path.dirname(dipole))
        mu = numbers(open(dipole).read())[:3]
        if len(mu) < 3:
            continue
        try:
            calcs[calc] = (mu, atoms(calc), annotation(calc))
        except (OSError, AttributeError, IndexError, ValueError):
            continue  # no structure to hold it against; nothing to check
    for calc, (mu, calc_atoms, note) in calcs.items():
        rel = os.path.relpath(calc, ROOT)
        size = math.sqrt(sum(m * m for m in mu))
        claims = [(m, -1) for m in re.findall(
            r"(\w+) (?:is |at )?(?:its |the )negative end", note)]
        claims += [(m, -1) for m in re.findall(r"negative end at (\w+)", note)]
        claims += [(m, 1) for m in re.findall(r"pointing [^.]*?towards (\w+)", note)]
        for name, want in claims:
            symbol = ELEMENTS.get(name.lower())
            if symbol is None or size < 0.01:
                continue
            checked += 1
            if side(calc_atoms, mu, symbol) != {want}:
                failures.append("%s: the note puts %s at the %s end; DIPOLE puts it "
                                "at the other" % (rel, name, "negative" if want < 0
                                                  else "positive (arrow head)"))
        best = re.search(r"the (largest|most ionic) of the \w+ polar diatomics", note)
        if best:
            checked += 1
            topic = os.path.dirname(os.path.dirname(os.path.dirname(calc)))

            def measure(entry):
                m, at, _ = entry
                d = math.dist(at[0][1], at[1][1])
                size = math.sqrt(sum(v * v for v in m))
                return size if best.group(1) == "largest" else \
                    size / (E_ANGSTROM_IN_DEBYE * d)
            diatomics = {c: e for c, e in calcs.items()
                         if c.startswith(topic + os.sep) and len(e[1]) == 2
                         and math.sqrt(sum(v * v for v in e[0])) > 0.01}
            top = max(diatomics, key=lambda c: measure(diatomics[c]))
            if top != calc:
                failures.append("%s: the note calls it the %s; %s has %.3f against %.3f"
                                % (rel, best.group(1), os.path.basename(top),
                                   measure(diatomics[top]), measure(calcs[calc])))
    for f in failures:
        print("FAIL  " + f)
    print("%d dipole statements checked in %d calculations" % (checked, len(calcs)))
    print("FAILED" if failures or not checked else "PASSED")
    return 1 if failures or not checked else 0


if __name__ == "__main__":
    sys.exit(main())
