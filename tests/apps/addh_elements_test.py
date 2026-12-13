#!/usr/bin/env python3
"""Builder: what Add Hydrogens actually adds to 1IEP - element and position
of every atom beyond the imported 4710 (#1443)."""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import fixture       # noqa: E402
import builder_import_pdb_test as bip   # noqa: E402

PDB = os.path.join(HERE, "..", "dock", "fixtures", "1iep.pdb")
SCRIPT = ["wait 2000", "import " + PDB, "wait 3000", "info",
          "menu Build|Add Hydrogen", "wait 20000", "info", "coords", "quit"]


def problemsIn(log):
    problems = []
    atoms = [int(m) for m in re.findall(r"BUILDER: atoms=(\d+)", log)]
    coords = re.findall(
        r"BUILDER: atom (\d+) (\S+) (-?[\d.]+) (-?[\d.]+) (-?[\d.]+)", log)
    formula = re.findall(r"BUILDER: formula=(\S+)", log)
    if not coords:
        print("FAIL no coords dumped; atoms=%s" % atoms)
        return ["no coords"]
    base = 4710
    added = [c for c in coords if int(c[0]) > base]
    kinds = {}
    for c in added:
        kinds[c[1]] = kinds.get(c[1], 0) + 1
    atOrigin = sum(1 for c in added
                   if abs(float(c[2])) < 1e-6 and abs(float(c[3])) < 1e-6
                   and abs(float(c[4])) < 1e-6)
    print("  atoms=%s  total dumped=%d  added=%d" %
          (atoms, len(coords), len(added)))
    print("  elements among the added: %s" % sorted(kinds.items()))
    print("  added atoms at the origin: %d" % atOrigin)
    print("  formula: %s" % (formula[-1][:160] if formula else "-"))
    nonH = sum(n for s, n in kinds.items() if s != "H")
    if nonH:
        problems.append("%d of the %d added atoms are not hydrogen: %s"
                        % (nonH, len(added), sorted(kinds.items())))
    if atOrigin:
        problems.append("%d added atoms sit at the origin" % atOrigin)
    print("%s  Add Hydrogens on 1IEP" % ("FAIL" if problems else "PASS"))
    return problems


def main():
    if not os.path.exists(PDB):
        print("SKIP: no 1iep.pdb fixture")
        return 77
    #  Borrow the import test's launcher (services, isolation, -pipe login)
    #  for this one script, rather than paying for all three of its cases.
    bip.CASES = [(SCRIPT, "builder-addh-elements", problemsIn)]
    return bip.main()


if __name__ == "__main__":
    sys.exit(main())
