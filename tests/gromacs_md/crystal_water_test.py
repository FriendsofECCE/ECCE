#!/usr/bin/env python3
"""GROMACS Prepare keeps the waters of a file and still fills the box.

Without gmx: the rule in the job script that tells a structure with a few
crystal waters from one that is solvated already, on made-up structures.
With gmx, through md.gmxprep, gromacs.launchpp and the job of gensub: Trp-cage
or its neutral first nine residues with 1, 50 and 250 waters, with and without
a cell in the file; systems Prepare made (one with salt, one with water of four
sites) prepared a second time with their cell, with none and with 1 1 1; and a
made-up membrane.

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
    m = re.search(r"""awk -v w="\$PRESOLV" -v cell=\S+ -v dist=\S+ '(.*?)' step1\.gro`""", text, re.S)
    return m.group(1) if m else None


AWKS = [a for a in (["awk"], ["mawk"], ["gawk"]) if shutil.which(a[0])]


def answer(prog, tmp, solute, waters, box, cell, note):
    """The rule's answer (cell, extent, round or fill), the same with every awk.
    solute = [(residue, number, atom, xyz)], waters = [xyz]."""
    lines = ["%5d%-5s%5s%5d%8.3f%8.3f%8.3f" % ((n % 100000, res, atom, 1) + tuple(p))
             for res, n, atom, p in solute]
    for i, p in enumerate(waters):
        for name in ("OW", "HW1", "HW2"):
            lines.append("%5d%-5s%5s%5d%8.3f%8.3f%8.3f" % ((i % 100000, "SOL", name, 1) + tuple(p)))
    path = os.path.join(tmp, "step1.gro")
    with open(path, "w") as h:
        h.write("t\n%d\n%s\n%s\n" % (len(lines), "\n".join(lines), box))
    outs = []
    for awk in AWKS:
        r = subprocess.run(awk + ["-v", "w=%d" % len(waters), "-v", "cell=%d" % cell, "-v", "dist=1.0",
                                  prog, path], stdout=subprocess.PIPE, universal_newlines=True)
        outs.append(r.stdout.split())
    check(all(o == outs[0] for o in outs), "every awk says the same (%s)" % note)
    print("  %-48s %5d waters -> %s" % (note, len(waters), " ".join(outs[0])))
    return outs[0][0] if outs[0] else ""


def grid(size, step):
    n = [int(s / step + 0.5) for s in size]
    return [tuple((i + 0.5) * s / m for i, s, m in zip(ijk, size, n))
            for ijk in ((i, j, k) for i in range(n[0]) for j in range(n[1]) for k in range(n[2]))]


def ball(centre, radius):
    """A globular chain: heavy atoms 0.26 nm apart, a hydrogen on each."""
    out = []
    names = ("N", "CA", "C", "O", "CB")
    for q in grid((2 * radius,) * 3, 0.26):
        p = tuple(c + x - radius for c, x in zip(centre, q))
        if math.dist(p, centre) <= radius:
            i = len(out)
            out.append(("LEU", 1 + i // 5, names[i % 5], p))
    whole = out[:len(out) // 5 * 5]
    whole += [("LEU", 1 + len(whole) // 5, a, p) for (_, _, _, p), a in zip(whole, ("N", "CA", "C"))]
    return [x for r, n, a, p in whole for x in ((r, n, a, p), (r, n, "H" + a, p))]


def rule_tests(tmp):
    prog = rule()
    if not check(prog, "the rule is found in gensub"):
        return
    boxes = (("its own cell", None, 1), ("no cell", "extent", 0), ("cell 1 1 1", "0.1 0.1 0.1", 1))

    def three(name, solute, waters, size, want):
        for (what, box, cell), right in zip(boxes, want):
            if box is None:
                box = "%.5f %.5f %.5f" % size
            elif box == "extent":
                pts = [s[3] for s in solute] + waters
                box = " ".join("%.5f" % (max(p[i] for p in pts) - min(p[i] for p in pts)) for i in range(3))
            got = answer(prog, tmp, solute, waters, box, cell, "%s, %s" % (name, what))
            check(got == right, "%s, %s: %s" % (name, what, right))

    mid = (3.0, 3.0, 3.0)
    chain = ball(mid, 1.6)
    heavy = len(chain) // 2
    near = sorted((p for p in grid((6, 6, 6), 0.31) if math.dist(p, mid) > 1.85),
                  key=lambda p: math.dist(p, mid))
    three("crystal, one water", chain, near[:1], (6, 6, 6), ("fill",) * 3)
    three("crystal, 0.2 per heavy atom", chain, near[:heavy // 5], (6, 6, 6), ("fill",) * 3)
    # one molecule in a cell it nearly fills, water in all that is left
    half = (1.65,) * 3
    tight = [p for p in grid((3.3,) * 3, 0.28) if math.dist(p, half) > 1.75]
    three("crystal, whole cell full", ball(half, 1.65), tight, (3.3,) * 3, ("fill",) * 3)
    box = [p for p in grid((6, 6, 6), 0.31) if math.dist(p, mid) > 1.8]
    three("water box", chain, box, (6, 6, 6), ("cell", "extent", "extent"))
    # chains on both sides of the wall, as a trajectory frame has them
    cut = [(r, n, a, tuple((x + 3) % 6 for x in p)) for r, n, a, p in chain]
    moved = [tuple((x + 3) % 6 for x in p) for p in box]
    three("water box, chain cut by the wall", cut, moved, (6, 6, 6), ("cell", "extent", "extent"))
    # the cell of a dodecahedron as a sheared brick
    a, h = 6.0, 6.0 / math.sqrt(2)
    shear = [(x + z / h * a / 2, y + z / h * a / 2, z) for x, y, z in grid((a, a, h), 0.31)]
    centre = (4.5, 4.5, h / 2)
    chain2 = ball(centre, 1.2)
    shear = [p for p in shear if math.dist(p, centre) > 1.4]
    for cell, right in ((1, "cell"), (0, "round")):
        got = answer(prog, tmp, chain2, shear, "6 6 %.5f 0 0 0 0 3 3" % h if cell else "9 9 %.5f" % h, cell,
                     "dodecahedron, %s" % ("its own cell" if cell else "no cell"))
        check(got == right, "dodecahedron: %s" % right)
    # lipids stand side by side over the wall: they are no chain
    lipid = [("POPC", 1 + i // 52, ("C%d" % (10 + i % 52) if i % 6 else "O%d" % (i % 52)), (x, y, z + 1.5))
             for i, (x, y, z) in enumerate(grid((6, 6, 3.8), 0.272))]
    lipid += [("POPC", n, "H1", p) for r, n, a, p in lipid] + [("POPC", n, "H2", p) for r, n, a, p in lipid[::2]]
    slab = [p for p in grid((6, 6, 6.8), 0.31) if not 1.4 < p[2] < 5.4]
    three("membrane", lipid, slab, (6, 6, 6.8), ("cell", "extent", "extent"))


DUMMY = "CRYST1    1.000    1.000    1.000  90.00  90.00  90.00 P 1           1\n"


def with_cell(source, target, cell):
    """The PDB file with its own cell (None), without ("") or with the line given."""
    with open(source) as h:
        lines = [l for l in h if cell is None or not l.startswith("CRYST1")]
    with open(target, "w") as h:
        h.writelines([cell or ""] + lines)


def membrane_pdb(path, rtp, side=4):
    """Two leaflets of side x side DMPC, chains stretched, in water: no real
    membrane, but as dense as one.  The hydrogens are those of the .rtp entry."""
    head = [("O11", 0, 0, 16.6), ("P", 0, 0, 18.1), ("O13", 1.4, 0, 18.6), ("O14", -1.4, 0, 18.6),
            ("O12", 0, 1.4, 18.6), ("C11", 0, 1.4, 20.0), ("C12", 0, 0.2, 20.9), ("N", 0, 0.6, 22.3),
            ("C13", 1.3, 1.3, 22.6), ("C14", -1.3, 1.3, 22.6), ("C15", 0, -0.7, 23.1),
            ("C1", 0, 0.9, 15.6), ("C2", 0, 0.2, 14.3), ("O21", -1.2, -0.5, 14.1), ("C21", -2.1, 0, 13.2),
            ("O22", -2.3, 1.2, 13.1), ("C3", 1.2, -0.7, 14.2), ("O31", 2.2, 0, 13.6), ("C31", 2.4, -0.2, 12.3),
            ("O32", 2.6, -1.3, 11.9)]
    for x, chain in ((-2.1, "2"), (2.4, "3")):
        head += [("C%s%d" % (chain, n), x + (0.4 if n % 2 else -0.4), 0, 13.2 - 1.0 * (n - 1) - (chain == "3"))
                 for n in range(2, 15)]
    entry = open(rtp).read().split("[ DMPC ]")[1].split("[ bonds ]")[1].split("[ impropers ]")[0]
    place, sites = {a: p for a, *p in head}, {}
    for one, two in (l.split()[:2] for l in entry.splitlines() if len(l.split()) >= 2):
        for h, c in ((one, two), (two, one)):
            if h[0] == "H" and c in place:
                k = sites[c] = sites.get(c, 0) + 1
                head.append((h, place[c][0] + 0.3 * (k - 2), place[c][1] + (0.9 if k % 2 else -0.9), place[c][2]))
    pitch, size, number, atoms = 7.8, 7.8 * side, 0, []
    for sign in (1, -1):
        for i in range(side):
            for j in range(side):
                number += 1
                atoms += [("DMPC", number, a, ((i + 0.5) * pitch + x, (j + 0.5) * pitch + sign * y, 33 + sign * (z + 1)))
                          for a, x, y, z in head]
    xyz = [a[3] for a in atoms]
    for p in grid((size, size, 66), 3.1):
        if abs(p[2] - 33) > 14 and min(math.dist(p, x) for x in xyz) > 2.6:
            number += 1
            atoms.append(("HOH", number, "O", p))
    with open(path, "w") as h:
        h.write("CRYST1%9.3f%9.3f%9.3f  90.00  90.00  90.00 P 1           1\n" % (size, size, 66))
        for i, (res, n, a, p) in enumerate(atoms):
            h.write("ATOM  %5d %-4s %-4sM%4d    %8.3f%8.3f%8.3f  1.00  0.00\n"
                    % ((i + 1, (" " + a) if len(a) < 4 else a, res, n) + tuple(p)))
        h.write("END\n")
    return sum(1 for a in atoms if a[0] == "HOH")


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
        if cell == DUMMY:
            h.write(cell)
        elif cell:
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
    for name, ff, conc, last, count, shell, cell in (
            ("neutral-1", amber, "0", 9, 1, 4.5, None),
            ("charged-50", "charmm27", "0.15", 20, 50, 4.5, None),
            ("dummy-50", amber, "0.15", 20, 50, 4.5, DUMMY),
            # OPLS-AA's TIP4P has a fourth site, and pdb2gmx calls it HO4
            ("four-sites-10", "oplsaa", "0", 9, 10, 4.5, None),
            ("cell-250", amber, "0.15", 20, 250, 8.0, 50.0)):
        waters = crystal_pdb(pdb, last, count, shell, cell)
        d = rt.prepare(gmx, home, tmp, name, recipe % (ff, "tip4p" if ff == "oplsaa" else "tip3p", conc), pdb)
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
    # what Prepare made, prepared once more: never filled twice
    crystal_pdb(pdb, 20, 50, 4.5, None)
    for water in ("tip3p", "tip4p"):
        first = rt.prepare(gmx, home, tmp, "salt-" + water, recipe % (amber, water, "0.15"), pdb)
        if first is None:
            continue
        mols = prepared(first)[0]
        whole = os.path.join(tmp, "whole.pdb")
        rt.run([gmx, "editconf", "-f", "ion.gro", "-o", whole], cwd=first)
        for what, cell in (("own cell", None), ("no cell", ""), ("cell 1 1 1", DUMMY)):
            again = os.path.join(tmp, "again.pdb")
            with_cell(whole, again, cell)
            d = rt.prepare(gmx, home, tmp, "again-%s-%s" % (water, what.replace(" ", "-")),
                           recipe % (amber, water, "0"), again)
            if d:
                twice, _, density = prepared(d)
                print("  %s, %s: %s, %.2f g/mL" % (water, what, twice, density))
                check(twice.get("SOL") == mols["SOL"], "a solvated system is not filled twice (%s)" % twice)
                check(0.87 < density < 1.1, "its box fits its water (%.2f g/mL)" % density)
    data = re.search(r"^Data prefix:\s*(\S+)", rt.run([gmx, "--version"])[1], re.M)
    rtp = os.path.join(data.group(1) if data else "/usr", "share/gromacs/top/charmm27.ff/lipids.rtp")
    if not os.path.exists(rtp):
        print("no lipids in this gmx: the membrane is not run")
        return
    for what, cell in (("own cell", None), ("no cell", ""), ("cell 1 1 1", DUMMY)):
        whole = os.path.join(tmp, "membrane.pdb")
        count = membrane_pdb(whole, rtp)
        with_cell(whole, pdb, cell)
        d = rt.prepare(gmx, home, tmp, "membrane-" + what.replace(" ", "-"),
                       recipe % ("charmm27", "tip3p", "0") + "IGNH=0\n", pdb)
        if d:
            mols = rt.molecules(os.path.join(d, "topol.top"))
            print("  membrane, %s: %s" % (what, mols))
            check(mols.get("SOL") == count, "a membrane in water gets no more (%d)" % count)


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
