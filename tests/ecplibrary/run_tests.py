#!/usr/bin/env python3
"""The effective core potentials of data/admin/basissets.

Every .POT: the local channel comes first, is the highest angular momentum and
holds numbers, and s, p, ... follow.  The writers for ORCA and Gaussian go by
position and drop an empty channel, NWChem's goes by the letter, so a file that
breaks the rule can be right for one code and wrong for the next.
The LANL sets: every number against the Basis Set Exchange (lanl_bse.json).
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "tools", "basissets"))
sys.dont_write_bytecode = True
import ecp_library as ecp  # noqa: E402


def main():
    problems = []
    names = sorted(n for n in os.listdir(ecp.LIBRARY) if n.endswith(".POT"))
    library = {n[:-4]: ecp.read_pot(os.path.join(ecp.LIBRARY, n)) for n in names}
    for stem, atoms in library.items():
        for symbol, atom in atoms.items():
            faults = ecp.structure_faults(atom)
            faults += ["channel %s is empty" % c[1] for c in atom["channels"][1:]
                       if not c[2]]
            problems += ["%s.POT %s: %s" % (stem, symbol, f) for f in faults]

    stored = json.load(open(os.path.join(HERE, "lanl_bse.json")))
    compared = 0
    for stem, source in ecp.BSE_NAME.items():
        if source not in stored["sets"]:
            continue
        symbols = stored["sets"][source].split()
        missing = set(symbols) - set(library[stem])
        if stem == "LANL2DZ":
            missing -= {"Hg", "Tl"}  # its orbital set has none for them either
        problems += ["%s.POT: %s is missing" % (stem, s) for s in sorted(missing)]
        for symbol in symbols:
            if symbol not in library[stem]:
                continue
            ncore, channels = stored["potentials"][symbol]
            lmax = len(channels) - 1
            theirs = {"ncore": ncore, "lmax": lmax, "channels": [
                (l, ecp.label(l, lmax), rows)
                for l, rows in zip([lmax] + list(range(lmax)), channels)]}
            problems += ["%s.POT %s: %s" % (stem, symbol, d) for d in
                         ecp.differences(library[stem][symbol], theirs)]
            compared += 1

    if not library or not compared:
        problems.append("nothing was read")
    print("\n".join(problems[:40]))
    print("%d files, %d LANL potentials compared, %d problems"
          % (len(library), compared, len(problems)))
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
