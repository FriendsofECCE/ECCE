#!/usr/bin/env python3
"""Structure files and scan reading for make_orca.sh (#564).

  structures.py WORKDIR            writes reactant-complex.xyz, cyclohexene-product.xyz,
                                   ts-neb.xyz, ts-guess.xyz (Diels-Alder, one atom numbering, from the ends of
                                   the shipped IRC) and phenol-water-complex.xyz into WORKDIR
  structures.py --scan-row CALC scan-max|s-cis
                                   the 0-based row of the finished relaxed scan with the highest
                                   energy, or the dihedral nearest 0 degrees
  structures.py --displace CALC XYZ A1 [A2 ...]
                                   the final geometry of a Gaussian Freq run moved by A1 along
                                   its first normal mode, A2 along the second, ...
  structures.py --half-chair XYZ   a half-chair cyclohexene in the reactant complex's numbering
"""
import math
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
TRJ = os.path.join(ROOT, "data/client/examples/organic/reactions/orca-diels_alder_irc/"
                   "diels_alder_irc_IRC_Full_trj.xyz")


def frames(path, energies=None):
    ls = open(path).read().splitlines()
    out, i = [], 0
    while i < len(ls) and ls[i].strip():
        n = int(ls[i].split()[0])
        out.append(ls[i + 2:i + 2 + n])
        if energies is not None:
            energies.append(float(ls[i + 1].split()[-1]))
        i += n + 2
    return out


def write(path, atoms, comment="x"):
    with open(path, "w") as h:
        h.write("%d\n%s\n" % (len(atoms), comment))
        for a in atoms:
            f = a.split() if isinstance(a, str) else a
            h.write("%s %.8f %.8f %.8f\n" % (f[0], float(f[1]), float(f[2]), float(f[3])))


def phenol_water():
    """Phenol O-H pointing at the water O, 1.9 A: a start for the optimiser."""
    atoms = []
    for k in range(6):
        a = math.radians(60 * k)
        atoms.append(("C", 1.395 * math.cos(a), 1.395 * math.sin(a), 0.0))
    for k in range(1, 6):
        a = math.radians(60 * k)
        atoms.append(("H", 2.48 * math.cos(a), 2.48 * math.sin(a), 0.0))
    ox = 1.395 + 1.36
    atoms.append(("O", ox, 0.0, 0.0))
    d = (math.cos(math.radians(71)), math.sin(math.radians(71)))
    hx, hy = ox + 0.96 * d[0], 0.96 * d[1]
    atoms.append(("H", hx, hy, 0.0))
    wx, wy = hx + 1.9 * d[0], hy + 1.9 * d[1]
    atoms.append(("O", wx, wy, 0.0))
    for sgn in (1, -1):
        c, s = math.cos(math.radians(52)), math.sin(math.radians(52))
        atoms.append(("H", wx + 0.96 * c * d[0], wy + 0.96 * c * d[1], sgn * 0.96 * s))
    return atoms


def output_text(calc):
    out = os.path.join(calc, "Outputs")
    files = [f for f in os.listdir(out) if f.endswith((".orcaout", ".g16out", ".out"))]
    if not files:
        raise SystemExit("no ORCA or Gaussian output in %s" % out)
    return open(os.path.join(out, files[0]), errors="replace").read()


def nums(text):
    """Fixed-width Fortran fields may touch: 180.00000-179.32876."""
    return [float(x) for x in re.findall(r"-?\d+\.\d+", text)]


def scan_rows(calc):
    """[(dihedral, energy)] from the relaxed-scan table of an ORCA or Gaussian output."""
    text = output_text(calc)
    k = text.rfind("The Calculated Surface using the 'Actual Energy'")
    if k >= 0:
        rows = []
        for l in text[k:].splitlines()[1:]:
            f = l.split()
            if len(f) == 2:
                rows.append((float(f[0]), float(f[1])))
            elif rows:
                break
        return rows
    k = text.rfind("Summary of Optimized Potential Surface Scan")
    if k < 0:
        raise SystemExit("no scan table")
    table = {}
    for l in text[k:].splitlines()[1:]:
        f = l.split()
        if not f or l.startswith(" -") or "GradGrad" in l:
            break
        if f[0] == "Eigenvalues":
            table.setdefault("E", []).extend(nums(l.split("--", 1)[1]))
        elif f[0][0] in "RAD" and f[0][1:].isdigit():
            table.setdefault(f[0], []).extend(nums(l.split(None, 1)[1]))
    # The scanned dihedral is the D row that moves most from point to point.
    ds = [v for n, v in table.items() if n.startswith("D") and len(v) > 2]
    if "E" not in table or not ds:
        raise SystemExit("unreadable scan summary")
    d = max(ds, key=lambda v: min(abs(v[i + 1] - v[i]) for i in range(len(v) - 1)))
    return list(zip(d, table["E"]))


def last_geometry(calc, xyz):
    """The last geometry of an ORCA or Gaussian output, written as .xyz."""
    text = output_text(calc)
    k = text.rfind("CARTESIAN COORDINATES (ANGSTROEM)")
    atoms = []
    if k >= 0:
        for l in text[k:].splitlines()[2:]:
            f = l.split()
            if len(f) != 4:
                break
            atoms.append((f[0], float(f[1]), float(f[2]), float(f[3])))
    else:
        k = max(text.rfind("Input orientation:"), text.rfind("Standard orientation:"))
        if k < 0:
            raise SystemExit("no geometry in the output")
        el = "X H He Li Be B C N O F Ne Na Mg Al Si P S Cl Ar".split()
        for l in text[k:].splitlines()[5:]:
            f = l.split()
            if len(f) != 6:
                break
            atoms.append((el[int(f[1])], float(f[3]), float(f[4]), float(f[5])))
    write(xyz, atoms)


def displace(calc, xyz, amps):
    """Moves off a saddle point along its imaginary modes.  The modes are printed in
    the standard orientation of the Freq step, so the geometry is taken from there."""
    text = output_text(calc)
    k = text.rfind("Standard orientation:")
    if k < 0:
        k = text.rfind("Input orientation:")
    el = "X H He Li Be B C N O F Ne Na Mg Al Si P S Cl Ar".split()
    atoms = []
    for l in text[k:].splitlines()[5:]:
        f = l.split()
        if len(f) != 6:
            break
        atoms.append([el[int(f[1])], float(f[3]), float(f[4]), float(f[5])])
    j = text.find(" Frequencies --", k)
    modes = []
    while j >= 0 and len(modes) < len(amps):
        lines = text[j:].splitlines()
        n = len(lines[0].split()) - 2
        a = next(i for i, l in enumerate(lines) if l.strip().startswith("Atom  AN"))
        rows = [l.split() for l in lines[a + 1:a + 1 + len(atoms)]]
        for m in range(n):
            modes.append([[float(r[2 + 3 * m + c]) for c in range(3)] for r in rows])
        j = text.find(" Frequencies --", j + 1)
    for amp, mode in zip(amps, modes):
        for at, d in zip(atoms, mode):
            for c in range(3):
                at[1 + c] += amp * d[c]
    write(xyz, [tuple(at) for at in atoms])


def half_chair():
    """Cyclohexene in its C2 half-chair (GFN2-xTB minimum), atoms numbered as the
    reactant complex: butadiene C 1-4 with its H 5-10, ethene C 11-12, H 13-16.
    Ring torsions 0, 16, -47, 64, -47, 16 degrees."""
    return [
        ("C", 1.4784, 0.0227, 0.2198), ("C", 0.7362, -1.2368, -0.1071),
        ("C", -0.5706, -1.2847, -0.3030), ("C", -1.4634, -0.0843, -0.2257),
        ("H", 2.2179, -0.1804, 0.9990), ("H", 2.0312, 0.3479, -0.6686),
        ("H", -2.1904, -0.1161, -1.0416), ("H", -2.0311, -0.1254, 0.7105),
        ("H", 1.3362, -2.1333, -0.1872), ("H", -1.0581, -2.2248, -0.5236),
        ("C", 0.5260, 1.1269, 0.6711), ("C", -0.6573, 1.2105, -0.2867),
        ("H", 0.1585, 0.9012, 1.6746), ("H", 1.0530, 2.0823, 0.7117),
        ("H", -1.2943, 2.0602, -0.0333), ("H", -0.2852, 1.3586, -1.3028),
    ]


def main(a):
    if a[0] == "--displace":
        displace(a[1], a[2], [float(v) for v in a[3:]])
        return
    if a[0] == "--half-chair":
        write(a[1], half_chair())
        return
    if a[0] == "--last-geometry":
        last_geometry(a[1], a[2])
        return
    if a[0] == "--scan-row":
        rows = scan_rows(a[1])
        if a[2] == "scan-max":
            print(max(range(len(rows)), key=lambda i: rows[i][1]))
        else:
            print(min(range(len(rows)), key=lambda i: abs((rows[i][0] + 180) % 360 - 180)))
        return
    work = a[0]
    en = []
    fr = frames(TRJ, en)
    write(os.path.join(work, "reactant-complex.xyz"), fr[-1])
    write(os.path.join(work, "cyclohexene-product.xyz"), fr[0])
    write(os.path.join(work, "ts-neb.xyz"), fr[-1])
    # QST3's third structure (Gaussian 16): the highest point of the shipped IRC.
    write(os.path.join(work, "ts-guess.xyz"), fr[max(range(len(fr)), key=lambda i: en[i])])
    write(os.path.join(work, "phenol-water-complex.xyz"), phenol_water())


main(sys.argv[1:])
