#!/usr/bin/env python3
"""What Prepare settles before pdb2gmx (scripts/parsers/gmx_protein.py).

Trp-cage (1L2Y) with its middle cut out, cut by the wall of a cell, and so on.
The Python of the launch check and the awk of the job must say the same.  Real
gmx judges the rest: no bond over a gap, and the charge the file asks for.
Without gmx the first part is tested alone.

    tests/gromacs_md/gmx_protein_test.py [-v]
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
from run_tests import check, PARSERS, run  # noqa: E402
sys.path.insert(0, PARSERS)
import gmx_protein  # noqa: E402
from gmx_protein import dist  # noqa: E402

if hasattr(math, "dist"):
    del math.dist       # Python 3.6 has none

FFS = ["amber99sb-ildn", "charmm27", "oplsaa", "gromos54a7"]
CELL = "CRYST1   30.000   30.000   30.000  60.00  60.00  90.00 P 1           1\n"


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


def protein():
    """The first model of 1L2Y, its lines."""
    text = open(os.path.join(rt.FIXTURES, "1l2y.pdb")).read().split("ENDMDL")[0]
    return [l + "\n" for l in text.split("\n") if l.startswith("ATOM")]


def number(line):
    return int(line[22:26])


def xyz(line):
    return [float(line[i:i + 8]) for i in (30, 38, 46)]


def moved(line, p, chain=None):
    return line[:21] + (chain if chain else line[21]) + line[22:30] + "%8.3f%8.3f%8.3f" % tuple(p) + line[54:]


def wrapped(lines):
    """Every atom inside the cell of CELL, as a program writes a molecule at the wall."""
    c, out = 30.0, []
    box = [(c, 0, 0), (0, c, 0), (c / 2, c / 2, c * math.sqrt(0.5))]
    for line in lines:
        p = [x + 1 for x in xyz(line)]
        for k in (2, 1, 0):
            n = math.floor(p[k] / box[k][k])
            p = [a - n * b for a, b in zip(p, box[k])]
        out.append(moved(line, p))
    return CELL + "".join(out)


def both(tmp, what, pdb, ff="oplsaa"):
    """Python's result; every awk must give the same."""
    text, notes, warnings = gmx_protein.rewrite(pdb, ff)
    with open(os.path.join(tmp, "protein.awk"), "w") as h:
        h.write(gmx_protein.awk_program())
    with open(os.path.join(tmp, "a.pdb"), "w") as h:
        h.write(pdb)
    want = sorted(["ECCE-PREPARE " + n for n in notes] + ["ECCE-PREPARE WARNING: " + w for w in warnings])
    for awk in ("mawk", "gawk", "awk"):
        if shutil.which(awk):
            got = subprocess.run([awk, "-v", "ff=" + ff, "-f", "protein.awk", "a.pdb"], cwd=tmp,
                                 stdout=subprocess.PIPE, stderr=subprocess.PIPE)
            said = got.stderr.decode()
            check(got.stdout.decode() == text and sorted(said.splitlines()) == want,
                  "%s: %s and Python agree %s" % (what, awk, said))
    return text, notes, warnings


def gapped(lines):
    return [l for l in lines if not 10 <= number(l) <= 12]


def gaps(tmp):
    whole = protein()
    text, notes, warnings = both(tmp, "whole", "".join(whole) + "TER\nEND\n")
    check(text == "".join(whole) + "TER\nEND\n" and not notes + warnings, "a whole chain is left alone")

    gap = gapped(whole)
    text, notes, warnings = both(tmp, "gap", "".join(gap) + "END\n")
    at = next(i for i, l in enumerate(gap) if number(l) == 13)
    check(text == "".join(gap[:at]) + "TER\n" + "".join(gap[at:]) + "END\n", "gap: one TER line and nothing else")
    check(len(warnings) == 1 and warnings[0].startswith(
        "Between ASP 9 and SER 13 of chain A, 3 residues are missing (0.66 nm). "), "gap: %s" % warnings)
    check(not both(tmp, "TER there", text)[2], "a TER line at the gap is enough")

    two = [l[:21] + " " + l[22:] for l in whole] + [moved(l, [x + 30 for x in xyz(l)], " ") for l in whole]
    text, notes, warnings = both(tmp, "two chains without a name", "".join(two))
    check(text.count("TER") == 1 and len(warnings) == 1 and
          re.match(r"SER 20 and ASN 1 follow each other in the file but are \d\.\d\d nm apart", warnings[0]),
          "two chains without a name: %s" % warnings)

    text, notes, warnings = both(tmp, "cut by the wall", wrapped(whole))
    rows = [l for l in text.split("\n") if l.startswith("ATOM")]
    off = max(abs(dist(xyz(rows[0]), xyz(r)) - dist(xyz(whole[0]), xyz(w))) for r, w in zip(rows, whole))
    check(off < 0.01 and not warnings and notes and "TER" not in text and
          notes[0].startswith("chain A is cut by the wall of its cell"), "cut by the wall: whole again (%g) %s" % (off, notes))
    text, notes, warnings = both(tmp, "gap and wall", wrapped(gap))
    check(text.count("TER") == 1 and len(warnings) == 1 and "3 residues" in warnings[0], "gap and wall: both are seen")
    dummy = "CRYST1    1.000    1.000    1.000  90.00  90.00  90.00 P 1           1\n" + "".join(gap)
    check(len(both(tmp, "no real cell", dummy)[2]) == 1, "the 1 x 1 x 1 cell of an NMR file is no cell")

    out = "Warning: Long Bond (168-170 = 0.659348 nm)\nWarning: Long Bond (168-170 = 0.659348 nm)\n"
    with open(os.path.join(tmp, "long"), "w") as h:
        h.write("x\n" + out)
    rc, said = run(["awk", "-f", "protein.awk", "part=long", "long"], cwd=tmp)
    check(said == "ECCE-PREPARE WARNING: %s\n" % gmx_protein.long_bonds(out)[0] and "too long: 1, the longest 0.66" in said,
          "bonds pdb2gmx calls long: %s" % said)
    check(gmx_protein.long_bonds("fine") == [], "no long bonds, nothing said")


def charged():
    """Hydrogens for charge +2 where names alone give +1: HIS 6 (from the ring of
    TRP) with both, LYS 8 with two, ASP 9 with one."""
    ring = {"CD1": "CD2", "NE1": "NE2", "CE2": "CE1", "CD2": "ND1", "HD1": "HD2", "HE1": "HE2"}
    out = []
    for line in protein():
        n, a = number(line), line[12:16].strip()
        if n == 6:
            if a not in ring and a not in "N CA C O CB CG H HA HB2 HB3".split():
                continue
            a = ring.get(a, a)
            line = line[:12] + " %-3s HIS" % a + line[20:]
        if (n, a) == (8, "HZ3"):
            continue
        out.append(line)
        new = {(6, "ND1"): "HD1", (9, "OD2"): "HD2"}.get((n, a))
        if new:
            out.append(line[:12] + " %-3s" % new + line[16:])
    return "".join(out) + "END\n"


def states(tmp):
    pdb = charged()
    for ff, acid in zip(FFS, ("ASH", "ASPP", "", "")):
        text, notes, warnings = both(tmp, "states, " + ff, pdb, ff)
        kept = [acid + ")"] if acid else []
        check([n.split("called ")[1] for n in notes] == ["HISH)", "LYSN)"] + kept and len(warnings) == 1 - len(kept) and
              all("ASP 9 chain A: protonated, no charge in the file. ECCE cannot set that" in w for w in warnings) and
              len(text) == len(pdb), "%s: three residues named after their hydrogens %s" % (ff, notes))
    bare = "".join(l + "\n" for l in pdb.split("\n") if l[12:16].strip()[:1] not in ("H", ""))
    check(both(tmp, "no hydrogens", bare)[0] == bare, "without hydrogens nothing is said or changed")
    end = "".join(l for l in pdb.splitlines(True) if l[:4] != "ATOM" or number(l) <= 9)
    warnings = both(tmp, "at an end", end, "amber99sb-ildn")[2]
    check(len(warnings) == 1 and "ASP 9" in warnings[0] and "at a chain end" in warnings[0],
          "AMBER has no protonated acid at a chain end: %s" % warnings)
    check("no such residue: it" in both(tmp, "other force field", pdb, "mine")[2][0], "a force field ECCE does not know")


def states_with_gmx(jobs):
    for ff in FFS:
        d = jobs.prepare(charged(), ff)
        renamed = ff[:5] in ("amber", "charm")
        check(d and abs(topology(d)[1] - (2 if renamed else 1)) < 1e-3, "%s: the charge the hydrogens say, or a warning" % ff)
        check(d and ("ECCE cannot set that" in log(d)) != renamed, "%s: the output says what is not kept" % ff)
        said = jobs.verify(charged(), ff)
        check(("accepted" in said) == renamed and ("ECCE-LAUNCH-WARNING" in said) != renamed, "%s: the launch check too" % ff)


class Jobs(object):
    def __init__(self, gmx, tmp):
        self.gmx, self.tmp, self.home, self.n = gmx, tmp, rt.Home(tmp, gmx), 0

    def pdb2gmx(self, pdb, ff, *more):
        """pdb2gmx on the file as it is."""
        with open(os.path.join(self.tmp, "raw.pdb"), "w") as h:
            h.write(pdb)
        return run([self.gmx, "pdb2gmx", "-f", "raw.pdb", "-ff", ff, "-water", "spc", "-o", "raw.gro", "-p", "raw.top",
                    "-i", "raw.itp"] + list(more), cwd=self.tmp)

    def verify(self, pdb, ff, more=""):
        """What Verify and Launch say."""
        self.n += 1
        d = os.path.join(self.tmp, "verify%d" % self.n)
        os.mkdir(d)
        for name, text in (("ecceSession.pdb", pdb), ("postParams", "inputFile: gromacs.gmxprep\nrunDir: %s\n" % d),
                           ("gromacs.gmxprep", "SOURCE=protein\nFF=%s\nWATER=spc\nIGNH=1\nMERGE=1\n%s" % (ff, more))):
            with open(os.path.join(d, name), "w") as h:
                h.write(text)
        return run([os.path.join(PARSERS, "gromacs.launchpp"), "-p", "postParams"], cwd=d)[1]

    def prepare(self, pdb, ff, more="", water=None):
        """The whole task; its run directory."""
        self.n += 1
        name = os.path.join(self.tmp, "in.pdb")
        with open(name, "w") as h:
            h.write(pdb)
        water = water or ("spc" if ff.startswith("gromos") else "tip3p")
        said = rt.check
        rt.check = lambda ok, what: said(ok or "accepts the structure" in what, what)   # a warning may replace it
        try:
            d = rt.prepare(self.gmx, self.home, self.tmp, "%s-%d" % (ff, self.n),
                           "SOURCE=protein\nFF=%s\nWATER=%s\nBOX=cubic\nDIST=1.0\nCONC=0\n%s" % (ff, water, more), name)
        finally:
            rt.check = said
        check(d is not None, "%s: Prepare runs" % ff)
        return d


def gaps_with_gmx(jobs):
    whole, end = protein(), "END\n"
    gap = "".join(gapped(whole)) + end
    for ff in FFS:
        check("Long Bond" in jobs.pdb2gmx(gap, ff, "-ignh")[1], "%s: pdb2gmx alone bonds over the gap" % ff)
    said = jobs.verify(gap, "oplsaa")
    check("accepted" not in said and "ECCE-LAUNCH-WARNING" in said and "SER 13 of chain A, 3 residues" in said,
          "Verify names the gap and does not say accepted: %s" % said)
    check("accepted" in jobs.verify("".join(whole) + end, "oplsaa"), "Verify accepts the whole chain")
    for ff, merge in (("amber99sb-ildn", 1), ("oplsaa", 0)):
        d = jobs.prepare(gap, ff, "MERGE=%d\n" % merge)
        if not d:
            continue
        out = log(d)
        check("Long Bond" not in out and "ECCE-PREPARE WARNING: Between ASP 9 and SER 13" in out and
              abs(topology(d)[1] - 1) < 1e-3, "%s: no bond over the gap, and the output says it" % ff)
        check(" residues=17 " in out, "%s: the summary counts both parts" % ff)
        rt.check_prepared(jobs.gmx, d)
    check("Long Bond" in jobs.pdb2gmx(wrapped(whole), "oplsaa", "-ignh")[1], "pdb2gmx alone bonds across the cell")
    d = jobs.prepare(wrapped(whole), "oplsaa")
    check(d and "Long Bond" not in log(d) and "is put together from" in log(d), "a chain cut by the wall is whole again")


def main():
    rt.verbose = "-v" in sys.argv
    gmx = rt.find_gmx()
    base = os.path.expanduser("~/.cache")
    os.makedirs(base, exist_ok=True)
    tmp = tempfile.mkdtemp(prefix="gmx-protein-", dir=base)
    try:
        gaps(tmp)
        states(tmp)
        if gmx:
            jobs = Jobs(gmx, tmp)
            gaps_with_gmx(jobs)
            states_with_gmx(jobs)
        else:
            print("gmx is not installed: only the changes to the file are tested")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print("%d failures" % len(rt.failures) if rt.failures else "all passed")
    return 1 if rt.failures else 0


if __name__ == "__main__":
    sys.exit(main())
