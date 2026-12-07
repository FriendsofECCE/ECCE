#!/usr/bin/env python3
"""The shipped Docking examples keep their residues (#1414).

Each example's stored molecule is a PDB complex.  If it is stored without the
PDB records -- as it was when the examples were made from an XYZ file -- the
Poses panel can name no contacting residue at all, the Contacts column is
empty and Show residue labels draws nothing, with nothing saying why.

    tests/dock/examples_residues_test.py

Regenerate with `tools/examples/redo_docking.py structure --build BUILD`.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
DOCKING = os.path.join(REPO, "data", "client", "examples", "docking")

#  The ligand each example docks, as its PDB residue name, and the least
#  number of residues its receptor has (a protein, not a handful of atoms).
EXPECTED = {"ache_huprine": ("HUX", 400),
            "hiv_protease_xk263": ("XK2", 150),
            "mpro_nirmatrelvir": ("4WI", 250)}


def residues(path):
    """[(residue name, number, chain)] in the MVM's pdb_list, one per atom."""
    text = open(path, errors="replace").read()
    if "pdb_list" not in text:
        return []
    out = []
    for line in text.split("pdb_list:", 1)[1].splitlines()[1:]:
        f = line.split()
        if len(f) < 4:
            break
        #  <coupling> <atom name> <residue name> <residue number> <chain>
        out.append((f[2], f[3], f[4] if len(f) > 4 else " "))
    return out


def main():
    failures = []
    for name, (ligand, least) in sorted(EXPECTED.items()):
        found = [p for p in
                 (os.path.join(DOCKING, d, "stored", name, "Parameters", "chemsys.mvm")
                  for d in os.listdir(DOCKING)) if os.path.exists(p)]
        if not found:
            failures.append("%s: no stored molecule" % name)
            continue
        res = residues(found[0])
        uniq = set(res)
        ok = len(uniq) >= least and any(r[0] == ligand for r in uniq)
        print("  %s %s: %d atoms, %d residues, %s %s" % (
            "ok  " if ok else "FAIL", name, len(res), len(uniq), ligand,
            "present" if any(r[0] == ligand for r in uniq) else "ABSENT"))
        if not ok:
            failures.append("%s: %d residues, %s %s" % (
                name, len(uniq), ligand,
                "present" if any(r[0] == ligand for r in uniq) else "absent"))
    print("FAILED: " + "; ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
