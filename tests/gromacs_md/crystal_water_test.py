#!/usr/bin/env python3
"""GROMACS Prepare keeps the waters of a file and still fills the box.

Without gmx: the rule in the job script that tells a structure with a few
crystal waters from one that is solvated already, on made-up structures.
With gmx, through md.gmxprep, gromacs.launchpp and the job of gensub: Trp-cage
or its neutral first nine residues with 1, 50 and 250 waters, with and without
a cell in the file, a water model with four sites, and a system Prepare made, prepared a second time.

    tests/gromacs_md/crystal_water_test.py [-v]
"""
import math
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import run_tests as rt  # noqa: E402
from run_tests import check, FIXTURES  # noqa: E402


def rule():
    """The awk program of the rule, as gensub writes it into the job."""
    text = open(os.path.join(rt.REPO, "scripts", "gensub"), encoding="latin-1").read()
    m = re.search(r"""awk -v w="\$PRESOLV" '(.*?)' step1\.gro`""", text, re.S)
    return m.group(1) if m else None


def solvated(prog, tmp, others, waters, box):
    """The rule's answer for others = [(residue, atom, count)] and so many waters."""
    lines = []
    for res, atom, count in others:
        lines += ["%5d%-5s%5s%5d%8.3f%8.3f%8.3f" % (1, res, atom, 1, 0, 0, 0)] * count
    for name in ("OW", "HW1", "HW2"):
        lines += ["%5d%-5s%5s%5d%8.3f%8.3f%8.3f" % (2, "SOL", name, 1, 0, 0, 0)] * waters
    path = os.path.join(tmp, "step1.gro")
    with open(path, "w") as h:
        h.write("t\n%d\n%s\n%s\n" % (len(lines), "\n".join(lines), box))
    out = subprocess.run(["awk", "-v", "w=%d" % waters, prog, path],
                         stdout=subprocess.PIPE, universal_newlines=True).stdout.split()
    print("  %5d waters, box %-16s -> %s" % (waters, box, out))
    return out[0] == "1"


def rule_tests(tmp):
    prog = rule()
    if not check(prog, "the rule is found in gensub"):
        return
    # about 14 000 g/mol, 17 nm3
    protein = [("ALA", "CA", 640), ("ALA", "N", 180), ("ALA", "O", 190), ("ALA", "HA", 960)]
    for n in (1, 50, 300):
        check(not solvated(prog, tmp, protein, n, "6 6 6"), "%d waters in a cell: not solvated" % n)
    check(not solvated(prog, tmp, protein, 1, "2.8 2.8 3"),
          "a protein that fills its own extent, and one water: not solvated")
    check(not solvated(prog, tmp, protein, 1, "2 2 2"), "a box smaller than the protein: not solvated")
    check(not solvated(prog, tmp, protein, 1, "0 0 0"), "no box: not solvated")
    check(solvated(prog, tmp, protein, 6500, "6 6 6"), "a full box: solvated")
    check(solvated(prog, tmp, protein, 5700, "6 6 6"), "a full box with loose edges: solvated")
    check(solvated(prog, tmp, protein, 4540, "6 6 4.24264 0 0 0 0 3 3"),
          "a full dodecahedron: solvated")
    lipid = [("POPC", "C1", 128 * 42), ("POPC", "O1", 128 * 8), ("POPC", "N1", 128),
             ("POPC", "P1", 128), ("POPC", "H1", 128 * 82)]
    check(solvated(prog, tmp, lipid, 4500, "6.4 6.4 7.3"), "a membrane in water: solvated")


def crystal_pdb(path, last, count, shell, cell):
    """Residues 1 to last of Trp-cage with water oxygens round them (within
    shell Angstrom).  Returns the oxygens relative to the first CA."""
    atoms = [l for l in open(os.path.join(FIXTURES, "1l2y.pdb"))
             if l.startswith("ATOM") and int(l[22:26]) <= last]
    xyz = [tuple(float(l[a:a + 8]) for a in (30, 38, 46)) for l in atoms]
    ca = [x for l, x in zip(atoms, xyz) if l[12:16].strip() == "CA"][0]
    low = [min(x[i] for x in xyz) - shell for i in range(3)]
    grid = ((low[0] + 3.1 * i, low[1] + 3.1 * j, low[2] + 3.1 * k)
            for i in range(18) for j in range(18) for k in range(18))
    waters = [p for p in grid if 2.7 < min(math.dist(p, x) for x in xyz) < shell][:count]
    assert len(waters) == count
    with open(path, "w") as h:
        if cell:
            h.write("CRYST1%9.3f%9.3f%9.3f%7.2f%7.2f%7.2f P 1           1\n"
                    % (cell, cell, cell, 90, 90, 90))
        h.writelines(atoms + ["TER\n"])
        for i, p in enumerate(waters):
            h.write("HETATM%5d  O   HOH A%4d    %8.3f%8.3f%8.3f  1.00  0.00           O\n"
                    % ((900 + i, 101 + i) + p))
        h.write("END\n")
    return [tuple((a - b) / 10 for a, b in zip(p, ca)) for p in waters]


def prepared(rundir):
    """Molecules, water oxygens relative to the first CA, density (g/mL)."""
    lines = open(os.path.join(rundir, "ion.gro")).read().splitlines()
    pos = [(l[5:10].strip(), l[10:15].strip(), tuple(float(l[a:a + 8]) for a in (20, 28, 36)))
           for l in lines[2:-1]]
    box = [float(x) for x in lines[-1].split()]
    ca = [p for r, a, p in pos if a == "CA"][0]
    oxygens = [tuple(x - y for x, y in zip(p, ca)) for r, a, p in pos if r in ("SOL", "HO4") and a == "OW"]
    mass = sum({"H": 1, "C": 12, "N": 14, "O": 16, "M": 0}.get(a.lstrip("0123456789")[0], 20) for _, a, _ in pos)
    mols = rt.molecules(os.path.join(rundir, "topol.top"))
    check(mols.get("SOL") == len(oxygens), "as many waters in the topology as in the structure")
    return mols, oxygens, mass * 0.00166054 / (box[0] * box[1] * box[2])


def gmx_tests(gmx, home, tmp):
    recipe = "SOURCE=protein\nFF=%s\nWATER=%s\nBOX=cubic\nDIST=1.0\nCONC=%s\n"
    pdb = os.path.join(tmp, "x.pdb")
    amber = "amber99sb-ildn"
    # neutral-1 needs no ions, so an unfilled box would pass without a word
    # OPLS-AA's TIP4P has a fourth site, and pdb2gmx calls it HO4
    for name, ff, conc, last, count, shell, cell in (
            ("neutral-1", amber, "0", 9, 1, 4.5, None),
            ("four-sites-10", "oplsaa", "0", 9, 10, 4.5, None),
            ("charged-50", "charmm27", "0.15", 20, 50, 4.5, None),
            ("cell-250", amber, "0.15", 20, 250, 8.0, 50.0)):
        waters = crystal_pdb(pdb, last, count, shell, cell)
        water = "tip4p" if ff == "oplsaa" else "tip3p"
        d = rt.prepare(gmx, home, tmp, name, recipe % (ff, water, conc), pdb)
        if d is None:
            continue
        mols, oxygens, density = prepared(d)
        print("  %s: %s, %.2f g/mL" % (name, mols, density))
        check(0.93 < density < 1.08, "the box is full (%.2f g/mL)" % density)
        check(all(min(math.dist(w, o) for o in oxygens) < 0.004 for w in waters),
              "every water of the file is where it was, none became an ion")
        out = open(os.path.join(d, "gromacs.gmxlog"), errors="replace").read()
        m = re.search(r"^Water molecules: (\d+) kept from the file, (\d+) added\.", out, re.M)
        ions = mols.get("NA", 0) + mols.get("CL", 0)
        check(m and int(m.group(1)) == count and count + int(m.group(2)) == mols["SOL"] + ions,
              "the report counts the waters kept and added (%s)" % (m and m.group(0)))
        check(conc == "0" or ions > 10, "the salt is there")
        check(" residues=%d " % last in out, "the summary counts the residues of the protein, not the waters")
        if name not in ("neutral-1", "four-sites-10"):
            continue
        # once more, from what this Prepare made
        again = os.path.join(tmp, "again.pdb")
        rt.run([gmx, "editconf", "-f", "ion.gro", "-o", again], cwd=d)
        d = rt.prepare(gmx, home, tmp, "again-" + name, recipe % (ff, water, "0"), again)
        if d:
            twice = prepared(d)[0]
            check(twice.get("SOL") == mols["SOL"], "a solvated system is not filled twice (%s)" % twice)


def main():
    rt.verbose = "-v" in sys.argv
    base = os.path.expanduser("~/.cache")
    os.makedirs(base, exist_ok=True)
    tmp = tempfile.mkdtemp(prefix="gmx-crystal-", dir=base)
    try:
        rule_tests(tmp)
        gmx = rt.find_gmx()
        if gmx is None:
            print("gmx is not installed: only the rule was tested")
        else:
            gmx_tests(gmx, rt.Home(tmp, gmx), tmp)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print("FAILED" if rt.failures else "OK")
    return 1 if rt.failures else 0


if __name__ == "__main__":
    sys.exit(main())
