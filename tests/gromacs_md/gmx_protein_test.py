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
from gmx_caps_test import topology, log  # noqa: E402
sys.path.insert(0, PARSERS)
import gmx_caps  # noqa: E402
import gmx_ends  # noqa: E402
import gmx_protein  # noqa: E402

FFS = ["amber99sb-ildn", "charmm27", "oplsaa", "gromos54a7"]
CELL = "CRYST1   30.000   30.000   30.000  60.00  60.00  90.00 P 1           1\n"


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


def both(tmp, what, pdb, ff="oplsaa", merge=True):
    """Python's result; every awk must give the same."""
    text, notes, warnings = gmx_protein.rewrite(pdb, ff, merge)
    with open(os.path.join(tmp, "protein.awk"), "w") as h:
        h.write(gmx_protein.awk_program())
    with open(os.path.join(tmp, "a.pdb"), "w") as h:
        h.write(pdb)
    want = sorted(["ECCE-PREPARE " + n for n in notes] + ["ECCE-PREPARE WARNING: " + w for w in warnings])
    for awk in ("mawk", "gawk", "awk"):
        if shutil.which(awk):
            got = subprocess.run([awk, "-v", "ff=" + ff, "-v", "merge=%d" % merge, "-f", "protein.awk", "a.pdb"], cwd=tmp,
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
    off = max(abs(math.dist(xyz(rows[0]), xyz(r)) - math.dist(xyz(whole[0]), xyz(w))) for r, w in zip(rows, whole))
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
    for ff, acid in zip(FFS, ("ASH", "ASPP", "ASPH", "ASPH")):
        text, notes, warnings = both(tmp, "states, " + ff, pdb, ff)
        check([n.split("called ")[1] for n in notes] == ["HISH)", "LYSN)", acid + ")"] and not warnings and
              len(text) == len(pdb), "%s: three residues named after their hydrogens %s" % (ff, notes))
    bare = "".join(l + "\n" for l in pdb.split("\n") if l[12:16].strip()[:1] not in ("H", ""))
    check(both(tmp, "no hydrogens", bare)[0] == bare, "without hydrogens nothing is said or changed")
    end = "".join(l for l in pdb.splitlines(True) if l[:4] != "ATOM" or number(l) <= 9)
    warnings = both(tmp, "at an end", end, "amber99sb-ildn")[2]
    check(len(warnings) == 1 and "ASP 9" in warnings[0] and "at a chain end" in warnings[0],
          "AMBER has no protonated acid at a chain end: %s" % warnings)
    check("no such residue: it" in both(tmp, "other force field", pdb, "mine")[2][0], "a force field ECCE does not know")


def cysteines():
    """Trp-cage with SER 13 as a Cys; its hydroxyl hydrogen becomes the one on the sulfur."""
    return [l[:12] + {"OG": " SG "}.get(l[12:16].strip(), l[12:16]) + " CYS" + l[20:] if number(l) == 13 else l
            for l in protein()]


def free_cysteine(tmp):
    whole = cysteines()
    bare = [l for l in whole if (number(l), l[12:16].strip()) != (13, "HG")]
    check(len(bare) == len(whole) - 1, "the Cys had its hydrogen")
    check(both(tmp, "Cys with its hydrogen", "".join(whole), "amber99sb-ildn")[1:] == ([], []), "a usual Cys: nothing said")
    text, notes, warnings = both(tmp, "Cys without it", "".join(bare), "amber99sb-ildn")
    check(notes == ["CYS 13 chain A: without its hydrogen, charge -1, as in the file (called CYM)"] and not warnings and
          "CYM" in text, "AMBER: a Cys without its hydrogen is CYM %s" % notes)
    for ff in FFS[1:]:
        text, notes, warnings = both(tmp, "Cys without it, " + ff, "".join(bare), ff)
        check(not notes and len(warnings) == 1 and "it gets its usual state" in warnings[0] and "CYM" not in text,
              "%s has no such residue: %s" % (ff, warnings))
    turning = [l for l in bare if l[12:16].strip() not in ("HG", "HG1", "HH")]
    check(both(tmp, "no hydrogen that turns", "".join(turning), "amber99sb-ildn")[1:] == ([], []),
          "a file without any hydrogen that turns says nothing about its Cys")
    # a second sulfur 2 Angstrom away: a bridge
    sg = next(l for l in bare if l[12:16] == " SG ")
    other = [moved(l, [a + b for a, b in zip(xyz(l), (2.0, 0, 0))], "B") for l in bare]
    pair = "".join(bare) + "TER\n" + "".join(other)
    text, notes, warnings = both(tmp, "bridge, merged", pair, "amber99sb-ildn")
    check(not notes and not warnings and sg in text, "a bridge between merged chains: nothing to say")
    warnings = both(tmp, "bridge, not merged", pair, "amber99sb-ildn", False)[2]
    check(len(warnings) == 1 and warnings[0].startswith(
        "CYS 13 chain A and CYS 13 chain B are bridged (0.20 nm), but their chains stay separate"),
        "a bridge between separate chains: %s" % warnings)
    return bare


def line(res, n, atom, p, chain="A", kind="HETATM", element="", alt=" "):
    return "%-6s%5d %-4s%s%-4s%s%4d    %8.3f%8.3f%8.3f  1.00  0.00          %2s\n" % (
        (kind, 1, atom if len(atom) > 3 else " " + atom, alt, res, chain, n) + tuple(p) + (element,))


def plus(p, *d):
    return [a + b for a, b in zip(p, d)]


def bonded(tmp, bare):
    """Side chains with a partner, and partners on the other side of the wall."""
    amber = "amber99sb-ildn"
    sg = xyz(next(l for l in bare if l[12:16] == " SG "))
    ligand = line("LIG", 90, "C1", plus(sg, 1.8, 0, 0), element="C") + line("LIG", 90, "C2", plus(sg, 3.3, 0, 0), element="C")
    text, notes, warnings = both(tmp, "Cys with a ligand", "".join(bare) + ligand, amber)
    check("CYM" not in text and len(warnings) == 1 and "bonded to LIG 90 chain A (0.18 nm)" in warnings[0],
          "a Cys bonded to a ligand keeps its state: %s" % warnings)
    zinc = line("ZN", 90, "ZN", plus(sg, 2.3, 0, 0), element="ZN")
    check("CYM" in both(tmp, "Cys at zinc", "".join(bare) + zinc, amber)[0], "a Cys at a metal is still CYM")
    cyx = "".join(moved(l, plus(xyz(l), 2, 0, 0), "B") for l in bare).replace(" CYS ", " CYX ")
    check("CYM" not in both(tmp, "CYS and CYX", "".join(bare) + "TER\n" + cyx, amber)[0], "a bridge to a CYX")
    cell = "CRYST1   40.000   40.000   40.000  90.00  90.00  90.00 P 1           1\n"
    far = "".join(moved(l, plus(xyz(l), 42, 0, 0), "B") for l in bare)
    text, notes, warnings = both(tmp, "bridge over the wall", cell + "".join(bare) + "TER\n" + far, amber)
    check("CYM" not in text and any("through the wall" in w for w in warnings), "a bridge over the wall: %s" % warnings)
    away = "".join(line("LIG", 90, a, plus(sg, x - 40, 0, 0), element="C") for a, x in (("C1", 1.8), ("C2", 3.3)))
    text, notes, warnings = both(tmp, "ligand over the wall", cell + "".join(bare) + away, amber)
    check(ligand in text and any("LIG 90 chain A goes to the chain" in n for n in notes), "the ligand comes along: %s" % notes)
    nz = next(l for l in protein() if (number(l), l[12:16].strip()) == (8, "NZ"))
    lys = "".join(l for l in protein() if (number(l), l[12:16].strip()) != (8, "HZ3"))
    base = line("PLP", 90, "C4A", plus(xyz(nz), 0.8, 0.8, 0.6), element="C")
    check("LYN" in both(tmp, "Lys", lys, amber)[0] or "LYSN" in both(tmp, "Lys", lys, amber)[0], "a Lys with two hydrogens")
    text, notes, warnings = both(tmp, "Lys with a ligand", lys + base, amber)
    check("LYSN" not in text and "bonded to PLP" in " ".join(warnings), "a Lys with a ligand keeps its state: %s" % warnings)


def small_things(tmp):
    whole, amber = protein(), "amber99sb-ildn"
    # a gap that a lattice vector would close
    c, n = [xyz(next(l for l in whole if (number(l), l[12:16].strip()) == k)) for k in ((9, "C"), (13, "N"))]
    d = [a - b + s for a, b, s in zip(c, n, (41.3, 0, 0))]
    cell = "CRYST1   40.000   40.000   40.000  90.00  90.00  90.00 P 1           1\n"
    jump = "".join(l if number(l) < 10 else moved(l, plus(xyz(l), *d)) for l in gapped(whole))
    text, notes, warnings = both(tmp, "gap at a lattice vector", cell + jump, amber)
    check("TER" in text and len(warnings) == 1 and "3 residues are missing" in warnings[0], "a gap stays open: %s" % warnings)
    # a real cell with one short axis, shorter than the longer side chains
    short = "CRYST1    9.600   60.000   60.000  90.00  90.00  90.00 P 1           1\n"
    cut = [moved(l, [xyz(l)[0] % 9.6] + xyz(l)[1:]) for l in whole]
    text, notes, warnings = both(tmp, "short axis", short + "".join(cut), amber)
    got = [xyz(l) for l in text.splitlines() if l.startswith("ATOM")]
    shift = got[0][0] - xyz(whole[0])[0]
    check(not warnings and all(abs(g[0] - xyz(l)[0] - shift) < 0.01 for g, l in zip(got, whole)),
          "a chain in a short cell is whole again %s" % warnings)
    # names at an end AMBER has not
    asph = "".join(whole[:0] + [l[:17] + "ASPH" + l[21:] if l[17:20] == "ASP" else l for l in whole if number(l) > 8])
    text, notes, warnings = both(tmp, "ASPH at an end", asph, amber)
    check("ASPH" not in text and "usual state" in " ".join(warnings), "ASPH at an end is ASP again")
    glu = line("GLUC", 1, "C1", (0, 0, 0)) + line("GLUH", 2, "N", (9, 0, 0)) + line("GLU", 3, "N", (18, 0, 0))
    check(gmx_caps.acids(glu)["GLU"] == ["1", "0"], "GLUC gets no answer in the menu: %s" % gmx_caps.acids(glu))
    # hydrogens come with a borrowed atom; mercury is no hydrogen; two kinds of residue in one place
    alt = (line("THR", 1, "N", (0, 0, 0), element="N") + line("THR", 1, "CB", (1, 0, 0), element="C", alt="A") +
           line("THR", 1, "OG1", (0, 1, 0), element="O", alt="A") + line("THR", 1, "CB", (1, 1, 0), element="C", alt="B") + line("THR", 1, "HB", (1, 2, 0), element="H", alt="B") +
           line("THR", 1, "CG2", (2, 1, 0), element="C", alt="B") + line("THR", 1, "HG21", (3, 1, 0), element="H", alt="B"))
    text = both(tmp, "borrowed atom", alt, amber)[0]
    check("HG21" in text and " HB " not in text and text.count(" CB ") == 1, "its hydrogens come along, no others")
    hg = line("HGX", 1, "C1", (0, 0, 0), element="C", alt="A") + "".join(
        line("HGX", 1, a, (x, 0, 0), element=e, alt="B") for a, x, e in (("C1", 1, "C"), ("HG", 3, "HG")))
    check(" HG " in both(tmp, "mercury", hg, amber)[0], "mercury is a heavy atom")
    two = line("SER", 1, "N", (0, 0, 0)) + line("THR", 1, "CB", (1, 0, 0), alt="A") + line("SER", 1, "CB", (1, 1, 0), alt="B")
    check("SER" not in both(tmp, "two kinds", two, amber)[0], "the shared atoms get the name of the kind used")
    # numbers no awk can count
    h36 = "".join(l[:22] + "A000" + l[26:] if number(l) == 13 else l for l in gapped(whole))
    check("follow each other" in both(tmp, "hybrid-36", h36, amber)[2][0], "a number like A000 is not counted")
    # a chromophore in the chain, and CHARMM's caps
    c, n = [xyz(next(l for l in whole if (number(l), l[12:16].strip()) == k)) for k in ((9, "C"), (11, "N"))]
    glh = [l[:17] + "ASPH" + l[21:] if number(l) == 9 else l for l in whole]
    cro = [line("CRO", 10, "N1", plus(c, 1.3, 0, 0), element="N") + line("CRO", 10, "C3", plus(n, 1.3, 0, 0), element="C")]
    inside = "".join([l for l in glh if number(l) < 10] + cro + [l for l in glh if number(l) > 10])
    check("ASH" in both(tmp, "chromophore", inside, amber)[0], "a residue next to a chromophore is no chain end")
    n9, c9 = [xyz(next(l for l in whole if (number(l), l[12:16].strip()) == (9, a))) for a in ("N", "C")]
    for ace, amide in (("C", "N"), ("CY", "NT")):
        first = line("ACE", 8, ace, plus(n9, 1.3, 0, 0), element="C") + "".join(l for l in glh if number(l) >= 9)
        last = "".join(l for l in glh if number(l) <= 9) + line("NME", 10, amide, plus(c9, 1.3, 0, 0), element="N")
        check("ASH" in both(tmp, "ACE", first, amber)[0] and "ASH" in both(tmp, "NME", last, amber)[0],
              "a residue next to a cap with its atom %s or %s is no chain end" % (ace, amide))
    check(not gmx_ends.rewrite(inside, True)[1] or "ASP 9" not in " ".join(gmx_ends.rewrite(inside, True)[1]), "nor for its oxygens")


def strands(tmp, jobs=None):
    """Nucleic acids: a gap, and a strand cut by the wall."""
    dna = []
    names = (("P", 0, 0), ("OP1", 0, 1.4), ("OP2", 0, -1.4), ("O5'", 1.6, 0), ("C5'", 2.4, 1), ("C4'", 3.6, 0.4), ("O4'", 3.5, -1),
             ("C1'", 4.8, -1.6), ("C2'", 5.9, -0.6), ("C3'", 4.9, 0.6), ("O3'", 5.2, 1.7), ("N1", 4.9, -3), ("C6", 3.8, -3.8),
             ("C5", 3.9, -5.1), ("C7", 2.7, -6), ("C4", 5.2, -5.7), ("O4", 5.4, -6.9), ("N3", 6.3, -4.9), ("C2", 6.2, -3.5), ("O2", 7.2, -2.8))
    for i in range(8):
        dna += [line("DT", i + 1, a, (3 + 6.6 * i + x, 20 + 1.7 * i + y, 5 + 0.3 * k % 1), kind="ATOM", element=a[0])
                for k, (a, x, y) in enumerate(names) if i or k > 2]
    whole = "".join(dna)
    check(both(tmp, "DNA", whole, "amber99sb-ildn") == (whole, [], []), "a whole strand is left alone")
    gap = "".join(l for l in dna if number(l) not in (4, 5))
    text, notes, warnings = both(tmp, "DNA with a gap", gap, "amber99sb-ildn")
    check(len(warnings) == 1 and "Between DT 3 and DT 6 of chain A, 2 residues are missing" in warnings[0] and "TER" in text and
          not any(l[12:16].strip() == "P" and number(l) == 6 for l in text.splitlines() if l.startswith("ATOM")),
          "a gap in a strand: %s" % warnings)
    cell = "CRYST1   30.000   50.000   50.000  90.00  90.00  90.00 P 1           1\n"
    text, notes, warnings = both(tmp, "DNA cut by the wall", cell + "".join(moved(l, [xyz(l)[0] % 30] + xyz(l)[1:]) for l in dna),
                                 "amber99sb-ildn")
    check(not warnings and len(notes) == 1 and [xyz(l) for l in text.splitlines()[1:] if l] == [xyz(l) for l in dna],
          "a strand cut by the wall is whole again: %s %s" % (notes, warnings))
    if jobs:
        ff = "amber99sb-ildn"
        check("Long Bond" in jobs.pdb2gmx(gap, ff, "-ignh", "-merge", "all")[1], "pdb2gmx alone bonds over the missing nucleotides")
        rc, out = jobs.pdb2gmx(gmx_protein.rewrite(gap, ff)[0], ff, "-ignh", "-merge", "all")
        check(rc == 0 and "Long Bond" not in out, "%s takes the strand with its gap %s" % (ff, out[-500:] if rc else ""))
        # CHARMM offers the ends of a strand in a menu only, and a protein's come first
        chain = "TER\n" + "".join(moved(l, plus(xyz(l), 60, 0, 0), "B") for l in protein())
        check(jobs.pdb2gmx(whole, "charmm27", "-ignh")[0] != 0, "pdb2gmx alone gives a strand the ends of a protein")
        for what, text, charge in (("strand", whole, -7), ("strand with a gap", gap, -4), ("strand and a protein", whole + chain, -6),
                                   ("protein and a strand", chain[4:] + "TER\n" + whole, -6)):
            check("accepted" in jobs.verify(text, "charmm27") or "can run" in jobs.verify(text, "charmm27"), "Verify takes a " + what)
            d = jobs.prepare(text + "END\n", "charmm27", "MERGE=0\n")
            check(d and abs(topology(d)[1] - charge) < 1e-3, "charmm27, %s: charge %d %s" % (what, charge, d and topology(d)))


def places(lines, n, want):
    """Residue n with the atoms want(name) asks for: the letters of its places, "" for one place."""
    out = []
    for line in lines:
        letters = want(line[12:16].strip()) if number(line) == n else ""
        for k, c in enumerate(letters):
            out.append(moved(line[:16] + c + line[17:], [x + 0.3 * k for x in xyz(line)]))
        if not letters:
            out.append(line)
    return out


def alternates(tmp):
    whole = [l for l in protein() if l[12:16].strip()[0] not in "H123"]
    side = "CB CG CD OE1 NE2".split()       # GLN 5
    text, notes, warnings = both(tmp, "two places", "".join(places(whole, 5, lambda a: "AB" if a in side else "")))
    check(text == "".join(whole) and not warnings and
          notes == ["alternate locations: A is used, the others are left out, in GLN 5 chain A"], "A of two places: %s" % notes)
    text, notes, warnings = both(tmp, "A lacks an atom", "".join(
        places(whole, 5, lambda a: "" if a not in side else "B" if a == "NE2" else "AB")))
    check(not warnings and "B is used" in notes[0] and text.count("GLN") == 9, "the complete place is taken: %s" % notes)
    b = [l for l in text.split("\n") if l[17:20] == "GLN" and l[12:16].strip() in side[:4]]
    check(all(abs(xyz(l)[0] - xyz(w)[0] - 0.3) < 1e-6 for l, w in
              zip(b, [w for w in whole if number(w) == 5 and w[12:16].strip() in side[:4]])), "and no atom of the other")
    text, notes, warnings = both(tmp, "none complete", "".join(
        places(whole, 5, lambda a: "" if a not in side else {"NE2": "B", "OE1": "A"}.get(a, "AB"))))
    check(text.count("GLN") == 9 and len(warnings) == 1 and "complete in GLN 5 chain A" in warnings[0],
          "no complete place: no atom is lost, and it is said: %s" % warnings)
    ser = [l[:16] + "B" + "THR" + l[20:] for l in whole if number(l) == 13]
    mixed = [l[:16] + "A" + l[17:] if number(l) == 13 else l for l in whole]
    at = 1 + max(i for i, l in enumerate(mixed) if number(l) == 13)
    text = both(tmp, "two kinds of residue", "".join(mixed[:at] + ser + mixed[at:]))[0]
    check(text == "".join(whole), "two kinds of residue under one number: the first is used")
    water = "HETATM  900  O  %sHOH A%4d      50.000  50.000  50.000  1.00  0.00           O\n"
    many = "".join(water % (c, n) for n in range(101, 111) for c in "AB")
    text, notes, warnings = both(tmp, "waters", many)
    check(text.count("HOH") == 10 and notes[0].endswith("HOH 106 chain A and 4 more"), "waters too, in one line: %s" % notes)


def models(tmp):
    one = "".join(protein())
    text, notes, warnings = both(tmp, "models", "".join("MODEL     %4d\n%sENDMDL\n" % (n, one) for n in (1, 2, 3)) + "END\n")
    check(text == "MODEL        1\n" + one + "ENDMDL\n" and len(warnings) == 1 and
          warnings[0].startswith("The file has 3 models; only the first is used."), "three models: %s" % warnings)
    check(not both(tmp, "one model", "MODEL        1\n" + one + "ENDMDL\nEND\n")[2], "one model: nothing said")


def zinc(tmp):
    bare = [l for l in cysteines() if l[12:16].strip()[0] not in "H123"]
    p = xyz(next(l for l in bare if l[12:16] == " SG "))
    ion = "HETATM  900 %s   %s A 201    " + "%8.3f%8.3f%8.3f" % (p[0] + 2.3, p[1], p[2]) + "  1.00  0.00\n"
    warnings = both(tmp, "zinc", "".join(bare) + ion % ("ZN", " ZN"))[2]
    check(len(warnings) == 1 and warnings[0].startswith("ZN 201 chain A is held by CYS 13 chain A. "), "zinc: %s" % warnings)
    check(not both(tmp, "sodium", "".join(bare) + ion % ("NA", " NA"))[2], "a sodium ion there: nothing said")
    given = [l for l in cysteines() if (number(l), l[12:16].strip()) != (13, "HG")]
    check(not both(tmp, "settled", "".join(given) + ion % ("ZN", " ZN"), "amber99sb-ildn")[2],
          "the file's hydrogens say it: nothing to warn of")


def states_with_gmx(jobs):
    for ff in FFS:
        d = jobs.prepare(charged(), ff)
        check(d and abs(topology(d)[1] - 2) < 1e-3, "%s: charge +2, as the hydrogens say" % ff)
    check("accepted" in jobs.verify(charged(), "oplsaa"), "Verify accepts the three states")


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
        alternates(tmp)
        models(tmp)
        zinc(tmp)
        bare = free_cysteine(tmp)
        bonded(tmp, bare)
        small_things(tmp)
        strands(tmp)
        if gmx:
            jobs = Jobs(gmx, tmp)
            strands(tmp, jobs)
            gaps_with_gmx(jobs)
            states_with_gmx(jobs)
            d = jobs.prepare("".join(bare) + "END\n", "amber99sb-ildn")
            check(d and abs(topology(d)[1]) < 1e-3, "a Cys without its hydrogen: charge 0 where the chain has +1")
        else:
            print("gmx is not installed: only the changes to the file are tested")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print("%d failures" % len(rt.failures) if rt.failures else "all passed")
    return 1 if rt.failures else 0


if __name__ == "__main__":
    sys.exit(main())
