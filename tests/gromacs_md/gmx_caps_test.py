#!/usr/bin/env python3
"""Prepare of a protein with capped ends (scripts/parsers/gmx_caps.py, #1508).

A piece of Trp-cage (residues 4 to 8, IQWLK, charge +1) with an acetyl cap cut
from residue 3 and a methylamide or amide cap cut from residue 9, as two
chains.  Real gmx judges: the job's topology must have the charge the caps
should give, and grompp must take it.  The Python of the launch check and the
awk of the job must say the same.

    tests/gromacs_md/gmx_caps_test.py [-v]

Exit status 77 (CTest SKIP) without gmx.
"""
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import run_tests as rt  # noqa: E402
from run_tests import check, PARSERS, run  # noqa: E402
sys.path.insert(0, PARSERS)
import gmx_caps
import gmx_check  # noqa: E402

FFS = ["gromos53a6", "gromos54a7", "charmm27", "oplsaa", "amber99sb-ildn"]


def peptide(chain, dx, start="ACE", end=None, methyl="CA", first=4):
    """Heavy atoms only; START and END are the caps' residue names or None."""
    rows = []
    for line in open(os.path.join(rt.FIXTURES, "1l2y.pdb")):
        if line.startswith("ENDMDL"):
            break
        if not line.startswith("ATOM") or line[12:16].strip()[0] in "H123":
            continue
        n, atom, res = int(line[22:26]), line[12:16].strip(), line[17:20]
        if n == first - 1 and start and atom in ("CA", "C", "O"):
            atom, res = methyl if atom == "CA" else atom, start
        elif n == 9 and end and atom in ("N", "CA") and (end, atom) != ("NH2", "CA"):
            atom, res = methyl if atom == "CA" else atom, end
        elif not first <= n <= 8:
            continue
        rows.append("ATOM  %5d  %-3s %3s %s%4d    %8.3f%s  1.00  0.00\n"
                    % (len(rows) + 1, atom, res, chain, n, float(line[30:38]) + dx, line[38:54]))
    return "".join(rows) + "TER\n"


def topology(d):
    """(atoms, charge) of the protein molecules that pdb2gmx wrote."""
    atoms, charge, part = 0, 0.0, ""
    names = [f for f in os.listdir(d) if f.startswith("topol_") and f.endswith(".itp")] or ["topol.top"]
    for name in names:
        for line in open(os.path.join(d, name)):
            line = line.split(";")[0].strip()
            if line.startswith("["):
                part = line.strip("[ ]")
            elif part == "atoms" and line and line[0] != "#":
                atoms += 1
                charge += float(line.split()[6])
    return atoms, round(charge, 3)


def log(d):
    return open(os.path.join(d, "gromacs.gmxlog"), errors="replace").read()


def twins(tmp, awkfile):
    rtp = {"opls": "[ ACE ]\n [ atoms ]\n CH3 a 0 1\n HH31 a 0 1\n C a 0 1\n O a 0 1\n [ bonds ]\n X Y\n"
                   "[ NAC ] ; amide\n [ atoms ]\n N a 0 1\n H a 0 1\n CH3 a 0 1\n HH31 a 0 1\n[ ALA ]\n [ atoms ]\n N a 0 1\n",
           "whole": "[ NMA ]\n[ atoms ]\nN a 0 1\nCH3 a 0 1\nO a 0 1\n[ CT3 ]\n[ atoms ]\nN a 0 1\nHN a 0 1\nCH3 a 0 1\n",
           "none": ""}
    row = "HETATM%5d %-4s %3s %s%4d       0.000   0.000   0.000  1.00  0.00\n"
    texts = {"caps": [(" CA", "ACE", "A", 1), ("1HH3", "ACE", "A", 1), (" C", "ACE", "A", 1), (" N", "ALA", "A", 2),
                      (" N", "NME", "A", 3), (" HN", "NME", "A", 3), (" C", "NME", "A", 3), (" N", "NH2", " ", 9)],
             "molecule": [(" N", "NMA", "A", 1), (" CA", "NMA", "A", 1), (" O", "NMA", "A", 1)]}
    for r, rtext in rtp.items():
        for t, rows in texts.items():
            pdb = "".join(row % ((i,) + x) for i, x in enumerate(rows, 1)) + "END\n"
            open(os.path.join(tmp, "a.rtp"), "w").write(rtext)
            open(os.path.join(tmp, "a.pdb"), "w").write(pdb)
            want, notes = gmx_caps.rewrite(pdb, rtext, "ff")
            got = subprocess.run(["awk", "-v", "ff=ff", "-f", awkfile, "part=rtp", "a.rtp", "part=pdb", "a.pdb"],
                                 cwd=tmp, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
            check(got.stdout.decode() == want and
                  got.stderr.decode() == "".join("ECCE-PREPARE " + n + "\n" for n in notes) and
                  (t == "caps") == bool(notes), "awk and Python agree: %s in %s (%s)" % (t, r, notes))
            if (r, t) == ("opls", "caps"):
                check(" CH3 ACE A   1" in want and "HH31 ACE" in want and " H   NAC A   3" in want and
                      " CH3 NAC A   3" in want, "the caps get the force field's names")
    # two chains with one name and one number: a cap, and the molecule
    pdb = "".join(row % ((i,) + x) for i, x in enumerate(texts["molecule"][:2], 1)) + "TER\n"
    pdb += "".join(row % ((i,) + x) for i, x in enumerate(texts["molecule"], 4)) + "END\n"
    open(os.path.join(tmp, "a.pdb"), "w").write(pdb)
    open(os.path.join(tmp, "a.rtp"), "w").write(rtp["whole"])
    want, notes = gmx_caps.rewrite(pdb, rtp["whole"], "ff")
    got = subprocess.run(["awk", "-v", "ff=ff", "-f", awkfile, "part=rtp", "a.rtp", "part=pdb", "a.pdb"],
                         cwd=tmp, stdout=subprocess.PIPE, stderr=subprocess.PIPE).stdout.decode()
    check(got == want and len(notes) == 1 and want.count(" CT3 ") == 2 and want.count(" NMA ") == 3,
          "chains that share a name do not share residues: %s" % notes)
    strand = ("Select start terminus type for DT-1\n 0: NH3+\n 2: 5'\n 3: None\nSelect end terminus type for A-8\n 0: COO-\n"
              " 4: 3'\n 5: None\nSelect start terminus type for ASN-1\n 0: NH3+\n 2: 5'\n"
              "Select start terminus type for DA5-1\n 0: 5TER\n 1: 5MET\n")
    open(os.path.join(tmp, "menus"), "w").write(strand)
    got = subprocess.run(["awk", "-f", awkfile, "part=menus", "menus"], cwd=tmp, stdout=subprocess.PIPE).stdout.decode()
    check(gmx_caps.answers(strand) == (["2", "4", "0", "0"], []) and got.split() == ["2", "4", "0", "0"],
          "the ends of a strand, not of a protein: %s" % got.split())
    menus = ("Select start terminus type for ACE-1\n 0: NH3+\n 3: None\nSelect end terminus type for LYS-8\n"
             " 0: COO-\n 2: None\nSelect end terminus type for NAC-9\n 0: COO-\n 1: COOH\n")
    for text, want in ((menus, (["3", "0", "0"], ["NAC-9"])), (menus[:menus.index("Select end terminus type for NAC")],
                                                               (["3", "0"], []))):
        open(os.path.join(tmp, "menus"), "w").write(text)
        got = subprocess.run(["awk", "-f", awkfile, "part=menus", "menus"], cwd=tmp,
                             stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        check(gmx_caps.answers(text) == want and got.stdout.decode().split() == want[0] and
              got.stderr.decode().split() == want[1] and got.returncode == (3 if want[1] else 0),
              "awk and Python give the same answers: %s" % (want,))


def own_cell(gmx, home, tmp):
    """BOX=cell: the box is the cell of the file, and the structure stays where it is."""
    recipe = "SOURCE=protein\nFF=amber99sb-ildn\nWATER=tip3p\nBOX=cell\nCONC=0\nMERGE=0\n"
    chain = peptide("A", 0, end="NME") + "END\n"
    cell = "CRYST1   34.000   36.000   38.000  90.00  90.00 120.00 P 1           1\n"
    pdb = os.path.join(tmp, "cell.pdb")
    for name, text in (("own cell", cell + chain), ("no cell", chain),
                       ("dummy cell", cell.replace("34", " 1").replace("36", " 1").replace("38", " 1") + chain)):
        with open(pdb, "w") as h:
            h.write(text)
        said = " ".join(t for t, _ in gmx_check.prepare({"BOX": "cell"}, pdb))
        check(("has none" in said) == (name != "own cell"), "%s: %s" % (name, said))
        if name != "own cell":
            continue
        d = rt.prepare(gmx, home, tmp, "cell", recipe, pdb)
        if not check(d is not None, "Prepare in the structure's own cell runs"):
            continue
        said = open(os.path.join(d, "gromacs.gmxlog"), errors="replace").read()
        check("box=cell a=3.400 b=3.600 c=3.800" in said and "gamma=120.00" in said, "the box is the cell of the file")
        ca = [r for r in open(os.path.join(d, "step2.gro")) if r[5:15].split() == ["ACE", "CH3"]]
        want = [float(r[k:k + 8]) / 10 for r in chain.split("\n")[:1] for k in (30, 38, 46)]
        check(ca and max(abs(float(ca[0][20 + 8 * k:28 + 8 * k]) - want[k]) for k in range(3)) < 2e-3,
              "the structure stays where it is: %s %s" % (ca, want))
    small = cell.replace("34.000", "16.000")
    with open(pdb, "w") as h:
        h.write(small + chain)
    found = gmx_check.prepare({"BOX": "cell"}, pdb)
    check(any("own copy in the next cell" in t and not stops for t, stops in found), "a small cell: warned %s" % found)


def main():
    rt.verbose = "-v" in sys.argv
    gmx = rt.find_gmx()
    if gmx is None:
        print("SKIP: gmx is not installed")
        return 77
    base = os.path.expanduser("~/.cache")
    os.makedirs(base, exist_ok=True)
    tmp = tempfile.mkdtemp(prefix="gmx-caps-", dir=base)
    try:
        awkfile = os.path.join(tmp, "caps.awk")
        with open(awkfile, "w") as h:
            h.write(gmx_caps.awk_program())
        twins(tmp, awkfile)
        home = rt.Home(tmp, gmx)
        rcp = "SOURCE=protein\nFF=%s\nWATER=%s\nBOX=cubic\nDIST=1.0\nCONC=0\nMERGE=%d\n"
        for ff in FFS:
            water = "spc" if ff.startswith("gromos") else "tip3p"
            end = "NH2" if ff.startswith("gromos") else "NME"   # GROMOS has no methylamide
            # chain A capped at both ends +1; B has a free C-terminus, 0;
            # C starts with a free N-terminus, +1 +1 -1
            pdb = os.path.join(tmp, ff + ".pdb")
            with open(pdb, "w") as h:
                h.write(peptide("A", 0, end=end) + peptide("B", 25) + peptide("C", 50, start=None) + "END\n")
            seen = {}
            for merge in (0, 1):
                d = rt.prepare(gmx, home, tmp, "%s-%d" % (ff, merge), rcp % (ff, water, merge), pdb)
                if not check(d is not None, "%s, merge %d: Prepare runs" % (ff, merge)):
                    continue
                seen[merge] = topology(d)
                check(abs(seen[merge][1] - 2) < 1e-3, "%s, merge %d: charge +2 (%.3f)" % (ff, merge, seen[merge][1]))
                rt.check_prepared(gmx, d, 1 if ff.startswith("gromos") else 0)
                out = log(d)
                check(out.count("ECCE-PREPARE capped end") == 3 and "capped end ACE 3 chain B" in out,
                      "%s: the output names the three capped ends" % ff)
            check(seen.get(0) == seen.get(1) is not None, "%s: merged and separate chains agree %s" % (ff, seen))
        # the atoms the caps add: ACE 6, NME 6; a free start has H3 for H, a free end one O more
        for ff in ("charmm27", "oplsaa", "amber99sb-ildn"):
            n = {}
            for name, text in (("both", peptide("A", 0, end="NME", methyl="CH3")), ("free", peptide("A", 0, start=None))):
                pdb = os.path.join(tmp, "one.pdb")
                with open(pdb, "w") as h:
                    h.write(text + "END\n")
                d = rt.prepare(gmx, home, tmp, "%s-%s" % (ff, name), rcp % (ff, "tip3p", 0), pdb)
                n[name] = topology(d) if d else (0, 9)
                check(("-ter" in log(d)) == (name == "both"), "%s, %s: -ter is used for caps only" % (ff, name))
            check(n["both"][0] - n["free"][0] == 12 - 3 and abs(n["both"][1] - 1) < 1e-3 and
                  abs(n["free"][1] - 1) < 1e-3, "%s: the caps have all their atoms, charge +1 (%s)" % (ff, n))
        own_cell(gmx, home, tmp)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print("%d failures" % len(rt.failures) if rt.failures else "all passed")
    return 1 if rt.failures else 0


if __name__ == "__main__":
    sys.exit(main())
