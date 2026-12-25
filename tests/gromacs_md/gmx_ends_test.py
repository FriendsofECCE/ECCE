#!/usr/bin/env python3
"""Prepare of a protein whose free chain ends have names of their own (scripts/parsers/gmx_ends.py, #1509).

The renaming alone, in the Python of the launch check and the awk of the job,
needs no gmx.  With gmx, a piece of Trp-cage (IQWLK, charge +1) goes in as two
chains without a TER line, where pdb2gmx does not know O1/O2 by itself, and as
one chain with water behind it; the result must be that of a file with the PDB's names.

    tests/gromacs_md/gmx_ends_test.py [-v]
"""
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
import gmx_ends  # noqa: E402
from gmx_caps_test import peptide, topology, log  # noqa: E402

FFS = ["gromos54a7", "charmm27", "oplsaa", "amber99sb-ildn"]
ROW = "%-6s%5d %-4s %3s %s%4d    %8.3f%8.3f%8.3f  1.00  0.00\n"


def rows(res, chain, n, names, tag="ATOM"):
    return "".join(ROW % (tag, i, a if len(a) > 3 else " " + a, res, chain, n, i, 10 * n, 0)
                   for i, a in enumerate(names.split(), 1))


def names(text):
    return [(int(l[22:26]), l[12:16].strip()) for l in text.split("\n") if l[:6] in ("ATOM  ", "HETATM")]


def renaming(tmp):
    """(what, PDB text, keep hydrogens, the notes)"""
    ala, lig, wat = "N CA C ", rows("LIG", "A", 9, "N CA C O1 O2 HT1", "HETATM"), rows("HOH", "A", 50, "O", "HETATM")
    cases = [("%s %s" % (a, b), rows("ALA", "A", 1, ala + "O") + rows("LYS", "A", 2, ala + a + " " + b), False,
              ["chain end LYS 2 chain A: %s -> O, %s -> OXT" % (a, b)])
             for a, b in (("O1", "O2"), ("OT1", "OT2"), ("OC1", "OC2"), ("O'", "O''"))]
    cases += [
        ("the PDB's names", rows("ALA", "A", 1, ala + "O OXT"), True, []),
        ("O and OT", rows("ALA", " ", 1, ala + "O OT"), False, ["chain end ALA 1: OT -> OXT"]),
        ("O and O1", rows("ALA", "A", 1, ala + "O O1"), False, ["chain end ALA 1 chain A: O1 -> OXT"]),
        ("a ligand and water", rows("ALA", "A", 1, ala + "O1 O2") + lig + wat, True,
         # the ligand has a backbone's names, so nothing says that the chain ends before it
         []),
        ("a ligand after TER", rows("ALA", "A", 1, ala + "O1 O2") + "TER\n" + lig + wat, True,
         ["chain end ALA 1 chain A: O1 -> O, O2 -> OXT"]),
        ("a ligand without a backbone", rows("ALA", "A", 1, ala + "O1 O2") + rows("BEN", "A", 9, "C1 O1 O2 HT1") + wat,
         True, ["chain end ALA 1 chain A: O1 -> O, O2 -> OXT"]),
        ("inside a chain", rows("ALA", "A", 1, ala + "O1 O2") + rows("SER", "A", 2, ala + "O OXT"), False, []),
        ("before a cap", rows("ALA", "A", 1, ala + "O1") + rows("NME", "A", 2, "N CH3"), False, []),
        ("two chains", rows("ALA", "A", 1, ala + "OT1 OT2") + rows("GLY", "B", 1, ala + "O1 O2"), False,
         ["chain end ALA 1 chain A: OT1 -> O, OT2 -> OXT", "chain end GLY 1 chain B: O1 -> O, O2 -> OXT"]),
        ("two models", rows("ALA", "A", 1, ala + "O1 O2") + "ENDMDL\n" + rows("ALA", "A", 1, ala + "O1 O2"), False,
         ["chain end ALA 1 chain A: O1 -> O, O2 -> OXT"] * 2),
        ("hydrogens kept", rows("ALA", "A", 1, "N HT1 HT2 HT3 CA C O") + rows("GLY", "A", 2, "N HN1 CA C O OXT"), True,
         ["chain end ALA 1 chain A: HT1 -> H1, HT2 -> H2, HT3 -> H3"]),
        ("hydrogens not used", rows("ALA", "A", 1, "N HT1 HT2 HT3 CA C O"), False, []),
        ("after ACE", rows("ACE", "A", 1, "CH3 C O") + rows("PRO", "A", 2, "N HN1 CA C OXT"), True, []),
    ]
    awkfile = os.path.join(tmp, "ends.awk")
    with open(awkfile, "w") as h:
        h.write(gmx_ends.awk_program())
    for what, pdb, keep, want in cases:
        pdb = "REMARK   1 O1\n" + pdb + "END\n"
        text, notes = gmx_ends.rewrite(pdb, keep)
        check(notes == want, "%s: %s" % (what, notes))
        check(len(text) == len(pdb) and [n for n, a in names(text)] == [n for n, a in names(pdb)] and
              (text != pdb) == bool(want), "%s: only the names change" % what)
        with open(os.path.join(tmp, "a.pdb"), "w") as h:
            h.write(pdb)
        for awk in ("mawk", "gawk", "awk"):
            if not shutil.which(awk):
                continue
            got = subprocess.run([awk, "-v", "keep=%d" % keep, "-f", awkfile, "a.pdb"], cwd=tmp,
                                 stdout=subprocess.PIPE, stderr=subprocess.PIPE)
            check(got.stdout.decode() == text and got.stderr.decode() == "".join("ECCE-PREPARE %s\n" % n for n in notes),
                  "%s: %s and Python agree %s" % (what, awk, got.stderr.decode()))


def chain(ident, dx, oxygens):
    """The free peptide with both oxygens at its end, the second one opposite the first."""
    lines = peptide(ident, dx, start=None).splitlines(True)[:-1]
    end = {l[12:16].strip(): l for l in lines if int(l[22:26]) == 8}
    c, o, ca = ([float(end[a][i:i + 8]) for i in (30, 38, 46)] for a in ("C", "O", "CA"))
    axis = [x - y for x, y in zip(c, ca)]
    k = 2 * sum((x - y) * u for x, y, u in zip(o, c, axis)) / sum(u * u for u in axis)
    second = [2 * x + k * u - y for x, u, y in zip(c, axis, o)]
    row = end["O"]
    out = [l if l is not row else l[:12] + " %-3s" % oxygens[0] + l[16:] for l in lines]
    return "".join(out) + row[:12] + " %-3s" % oxygens[1] + row[16:30] + "%8.3f%8.3f%8.3f" % tuple(second) + row[54:]


def with_gmx(gmx, tmp):
    home = rt.Home(tmp, gmx)
    rcp = "SOURCE=protein\nFF=%s\nWATER=%s\nBOX=cubic\nDIST=1.0\nCONC=0\nMERGE=%d\nIGNH=%d\n"
    water = "HETATM  900  O   HOH A 101      12.000  30.000  12.000  1.00  0.00\n"
    pdb = os.path.join(tmp, "in.pdb")

    def go(name, text, *values):
        with open(pdb, "w") as h:
            h.write(text + "END\n")
        return rt.prepare(gmx, home, tmp, name, rcp % values, pdb)

    for ff in FFS:
        model = "spc" if ff.startswith("gromos") else "tip3p"
        d = go(ff + "-pdb", chain("A", 0, ("O", "OXT")) + "TER\n" + chain("B", 25, ("O", "OXT")) + "TER\n",
               ff, model, 0, 1)
        want = topology(d) if d else None
        check(d and "chain end" not in log(d), "%s: the PDB's names stay as they are" % ff)
        for merge in (0, 1):
            d = go("%s-%d" % (ff, merge), chain("A", 0, ("O1", "O2")) + chain("B", 25, ("OT1", "OT2")),
                   ff, model, merge, 1)
            if not check(d is not None, "%s, merge %d: Prepare runs" % (ff, merge)):
                continue
            check(topology(d) == want and abs(want[1] - 2) < 1e-3, "%s: same atoms, charge +2 (%s, %s)"
                  % (ff, topology(d), want))
            rt.check_prepared(gmx, d, 1 if ff.startswith("gromos") else 0)
            check(re.findall(r"^ECCE-PREPARE (chain end.*)", log(d), re.M) ==
                  ["chain end LYS 8 chain A: O1 -> O, O2 -> OXT", "chain end LYS 8 chain B: OT1 -> O, OT2 -> OXT"],
                  "%s: the output names both ends" % ff)
        # water right behind the chain: pdb2gmx stops without the renaming
        text = chain("A", 0, ("OT", "O")) + water
        for what, stops in ((text, True), (gmx_ends.rewrite(text, False)[0], False)):
            with open(pdb, "w") as h:
                h.write(what + "END\n")
            rc, out = run([gmx, "pdb2gmx", "-f", pdb, "-ff", ff, "-water", model, "-ignh"], cwd=tmp)
            check((rc != 0) == stops, "%s: water behind the chain, %s" % (ff, "as it is" if stops else "renamed"))
        # hydrogens of the file itself, with other names at the start of chain B
        with open(pdb, "w") as h:
            h.write(chain("A", 0, ("O", "OXT")) + "END\n")
        rc, out = run([gmx, "pdb2gmx", "-f", pdb, "-ff", ff, "-water", model, "-o", "full.pdb"], cwd=tmp)
        if not check(rc == 0, "%s: a structure with hydrogens" % ff):
            continue
        full = [l for l in open(os.path.join(tmp, "full.pdb")) if l.startswith("ATOM")]
        second = [l[:12] + re.sub(r"^ H([123]) ", r" HT\1", l[12:16]) + l[16:21] + "B" + l[22:30] +
                  "%8.3f" % (float(l[30:38]) + 25) + l[38:] for l in full]
        d = go(ff + "-keep", "".join(full + second), ff, model, 0, 0)
        check(d and topology(d) == want and "chain end ILE 4 chain B: HT1 -> H1, HT2 -> H2, HT3 -> H3" in log(d),
              "%s: hydrogens kept, HT1 to HT3 at the start" % ff)


def main():
    rt.verbose = "-v" in sys.argv
    base = os.path.expanduser("~/.cache")
    os.makedirs(base, exist_ok=True)
    tmp = tempfile.mkdtemp(prefix="gmx-ends-", dir=base)
    try:
        renaming(tmp)
        gmx = rt.find_gmx()
        if gmx:
            with_gmx(gmx, tmp)
        else:
            print("gmx is not installed: only the renaming was tested")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print("%d failures" % len(rt.failures) if rt.failures else "all passed")
    return 1 if rt.failures else 0


if __name__ == "__main__":
    sys.exit(main())
