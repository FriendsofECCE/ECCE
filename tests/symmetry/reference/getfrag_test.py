#!/usr/bin/env python3
"""getfrag_cpp must keep the atoms that the Fortran getfrag kept, in order.

The answers are stored in getfrag_kept.json, so no Fortran is needed. The
coordinates have all their digits: which of several equivalent atoms is kept
depends on the last one, and the corpus, with six digits, cannot show it.

  getfrag_test.py --impl DIR
  getfrag_test.py --write DIR [--against PROGRAM]    store new answers of the
      Fortran in DIR; cases that PROGRAM answers differently are preferred
"""
import argparse
import json
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import compare_random as R

STORED = os.path.join(os.path.dirname(os.path.abspath(__file__)), "getfrag_kept.json")


def kept(exe, case):
    rc, out = R.run(exe, R.deck(case["atoms"], case["threshold"], case["group"]))
    return [int(v) for v in out.split()[1:]] if rc == 0 else "status %d" % rc


def write(directory, against):
    rng, cases = random.Random(1458), []
    exe = R.program(directory, "getfrag")
    for group in R.GROUPS:
        ops = R.operations(directory, "symops", group)
        plain, telling = [], []
        for n in range(400 if against else 8):
            atoms, threshold = R.irreducible_deck(rng, ops, n)
            if len(atoms) > max(16, len(ops)):
                continue
            case = {"group": group, "threshold": threshold, "atoms": atoms}
            case["kept"] = kept(exe, case)
            if against and kept(against, case) != case["kept"]:
                telling.append(case)
            elif len(plain) < 4:
                plain.append(case)
        cases += plain + sorted(telling, key=lambda c: len(c["atoms"]))[:2]
    with open(STORED, "w") as f:
        f.write("[\n" + ",\n".join(json.dumps(c) for c in cases) + "\n]\n")
    print("%d cases written" % len(cases))


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--impl", help="directory of getfrag_cpp")
    ap.add_argument("--write", metavar="DIR")
    ap.add_argument("--against", metavar="PROGRAM")
    a = ap.parse_args()
    if a.write:
        write(a.write, a.against)
        return 0
    if not a.impl:
        ap.error("--impl or --write")
    exe, bad = R.program(a.impl, "getfrag_cpp"), 0
    with open(STORED) as f:
        cases = json.load(f)
    # The groups the Fortran had no table for, and lower case as ECCE writes it.
    ring = [["C", 6, [1.4, 0.0, 0.0]], ["H", 1, [2.5, 0.0, 0.0]]]
    cases += [{"group": g, "threshold": 0.01, "atoms": ring, "kept": [1, 2]}
              for g in ("D7h", "C10v")]
    cases.append({"group": "XYZ", "threshold": 0.01, "atoms": ring, "kept": "status 3"})
    cases.append({"group": "C1", "threshold": 0.01, "atoms": [], "kept": []})
    # A blank tag is a tag; the three atoms are not images of each other.
    cases.append({"group": "CS", "threshold": 0.01, "kept": [1, 2, 3], "atoms": [
        ["", 0, [0.0, 0.0, 0.5]], ["A B", 0, [0.0, 0.0, 1.0]], ["A C", 0, [0.0, 0.0, -1.0]]]})
    for case in cases:
        got = kept(exe, case)
        if got != case["kept"]:
            bad += 1
            print("FAIL %s, %d atoms: expected %s, got %s" % (
                case["group"], len(case["atoms"]), case["kept"], got))
    print("getfrag_cpp: %d cases, %d failed" % (len(cases), bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
