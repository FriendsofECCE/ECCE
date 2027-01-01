#!/usr/bin/env python3
"""Builder: Clean and Refine (#1616) on inorganic and organometallic compounds,
and which elements H..Rn ECCE-SE handles at all.

    tests/apps/refine_table_test.py [--build DIR] [--se ECCE-SE] [--keep] [--dry]
A measurement, not a check. Part 1: one headless Builder imports each compound
(MVM files written here, M-L bonds started at 2.10 A, 2.40 A to Cl, 2.50 A to
lanthanide O; ferrocene and Mo7O24 from the Structure Library, acetylacetone
from SMILES), runs Clean three times and Refine once from the same start, and
prints per compound
    TABLE <name> atoms=N clean=S refine=S steps=N status=... | M-L start/clean/refine/lit
The Builder without a calculation has no charge or multiplicity of its own, so
the ecce-se the Builder runs is a wrapper: it logs what the Builder passed and
runs ecce-se with the compound's real charge and unpaired electrons.
Part 2: ecce-se --opt on one small species per element H..Rn (XH, XH2, XH3,
XH4, HX, XH+ for the noble gases, MH for d and f elements), 60 s each:
    SWEEP <Z> <symbol> <species> chrg uhf rc seconds status
Exit status 77 (skip) without Xvfb, the built Builder or ecce-se. ctest labels
manual;long: normal runs leave it out. --dry prints the script and the sweep
species only.
"""
import argparse
import math
import os
import re
import shutil
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
LIB = os.path.join(REPO, "data", "client", "StructureLibrary")
SWEEP_LIMIT = 60


def unit(v):
    n = math.sqrt(sum(c * c for c in v))
    return [c / n for c in v]


def cross(a, b):
    return [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2],
            a[0] * b[1] - a[1] * b[0]]


def lin(*terms):
    """Sum of (factor, vector) pairs."""
    return [sum(f * v[i] for f, v in terms) for i in range(3)]


def perps(u):
    a = [1.0, 0.0, 0.0] if abs(u[0]) < 0.9 else [0.0, 1.0, 0.0]
    p1 = unit(cross(u, a))
    return p1, cross(u, p1)


AXES = [[1, 0, 0], [-1, 0, 0], [0, 1, 0], [0, -1, 0], [0, 0, 1], [0, 0, -1]]


def ammine(u, r):
    n = lin((r, u))
    p1, p2 = perps(u)
    hs = [lin((1, n), (0.37, u), (0.95 * math.cos(2 * math.pi * k / 3), p1),
              (0.95 * math.sin(2 * math.pi * k / 3), p2)) for k in range(3)]
    return [("N", n)] + [("H", h) for h in hs]


def aqua(u, r):
    o = lin((r, u))
    p1, _p2 = perps(u)
    return [("O", o), ("H", lin((1, o), (0.59, u), (0.76, p1))),
            ("H", lin((1, o), (0.59, u), (-0.76, p1)))]


def antiprism(r):
    """Eight directions of a square antiprism."""
    th = math.radians(59.3)
    out = []
    for k in range(4):
        for z, off in ((1, 0.0), (-1, 45.0)):
            ph = math.radians(90.0 * k + off)
            out.append([math.sin(th) * math.cos(ph), math.sin(th) * math.sin(ph),
                        z * math.cos(th)])
    return out


def build(kind):
    o = [0.0, 0.0, 0.0]
    if kind == "crco6":
        atoms = [("Cr", o)]
        for u in AXES:
            atoms += [("C", lin((2.10, u))), ("O", lin((3.25, u)))]
        return atoms
    if kind == "cisplatin":
        atoms = [("Pt", o)] + ammine([1, 0, 0], 2.10) + ammine([0, 1, 0], 2.10)
        return atoms + [("Cl", [-2.40, 0, 0]), ("Cl", [0, -2.40, 0])]
    if kind == "coamm":
        atoms = [("Co", o)]
        for u in AXES:
            atoms += ammine(u, 2.10)
        return atoms
    if kind == "zeise":
        y = math.sqrt(2.10 ** 2 - 0.69 ** 2)
        atoms = [("Pt", o), ("Cl", [2.40, 0, 0]), ("Cl", [-2.40, 0, 0]),
                 ("Cl", [0, -2.40, 0]), ("C", [0, y, 0.69]), ("C", [0, y, -0.69])]
        for z in (1, -1):
            for x in (0.924, -0.924):
                atoms.append(("H", [x, y + 0.25, z * 1.21]))
        return atoms
    if kind == "xef4":
        return [("Xe", o)] + [("F", lin((2.10, u))) for u in AXES[:4]]
    if kind in ("gdaq", "laaq"):
        atoms = [("Gd" if kind == "gdaq" else "La", o)]
        for u in antiprism(2.50):
            atoms += aqua(u, 2.50)
        return atoms
    if kind == "uranyl":
        return [("U", o), ("O", [0, 0, 1.85]), ("O", [0, 0, -1.85])]
    raise ValueError(kind)


#  name, source (a kind for build() or a Structure Library file), charge,
#  unpaired electrons, [(metal, ligand, nearest ligands per metal)], literature.
COMPOUNDS = [
    ("ferrocene", "Small_organic_molecules/Arenes/Ferrocene.mvm", 0, 0,
     [("Fe", "C", 10)], "Fe-C 2.064 (gas-phase electron diffraction)", "fc"),
    ("acetylacetone", "smiles:CC(=O)CC(=O)C", 0, 0, [],
     "no diketo reference; acetone C=O 1.213, C-C 1.520 (gas-phase ED)", "acac"),
    ("Cr(CO)6", "crco6", 0, 0, [("Cr", "C", 6)],
     "Cr-C 1.918 (gas-phase electron diffraction)"),
    ("cisplatin", "cisplatin", 0, 0, [("Pt", "N", 2), ("Pt", "Cl", 2)],
     "Pt-N 2.01-2.05, Pt-Cl 2.33 (crystal)"),
    ("[Co(NH3)6]3+", "coamm", 3, 0, [("Co", "N", 6)], "Co-N 1.96 (crystal)"),
    ("[PtCl3(C2H4)]-", "zeise", -1, 0, [("Pt", "C", 2), ("Pt", "Cl", 3)],
     "Pt-C 2.13, Pt-Cl 2.30 cis / 2.34 trans (crystal, K salt)"),
    ("Mo7O24(6-)",
     "Inorganic/Polyoxometalates/Isopolyanions_of_V_Mo_and_W/Mo7O24_6-.mvm", -6, 0,
     [("Mo", "O", 2)], "Mo=O terminal 1.71-1.73 (crystal, ammonium salt)"),
    ("XeF4", "xef4", 0, 0, [("Xe", "F", 4)], "Xe-F 1.95 (crystal)"),
    ("[Gd(H2O)8]3+", "gdaq", 3, 7, [("Gd", "O", 8)],
     "Gd-O 2.41 (aqua ion in water, EXAFS)"),
    ("[La(H2O)8]3+", "laaq", 3, 0, [("La", "O", 8)],
     "La-O 2.55 (aqua ion in water, EXAFS, 9 waters)"),
    ("UO2(2+)", "uranyl", 2, 0, [("U", "O", 2)], "U=O 1.76 (crystal, uranyl salts)"),
]
CLEANS = 3


def writeMvm(path, name, atoms):
    with open(path, "w") as f:
        f.write("title:          %s\ntype:           molecule\n"
                "cell_units:     angstroms\nnum_atoms:      %d\n"
                "atom_info:      symbol cart\natom_list:\n" % (name, len(atoms)))
        for sym, p in atoms:
            f.write("  %-3s %10.5f %10.5f %10.5f\n" % (sym, p[0], p[1], p[2]))


def firstAtom(path):
    """(atom count, first symbol) of an MVM file: the wrapper's key."""
    text = open(path, errors="replace").read()
    n = int(re.search(r"num_atoms:\s*(\d+)", text).group(1))
    sym = re.search(r"atom_list:\s*\n\s*(\S+)", text).group(1)
    return n, sym


def prepare(work):
    """[(compound, mvm path, key)] and the script lines."""
    out = []
    lines = ["wait 3000"]
    for c in COMPOUNDS:
        name, source, charge, uhf = c[0], c[1], c[2], c[3]
        if source.startswith("smiles:"):
            # Tools > Add from SMILES...; acetylacetone C5H8O2, carbon first.
            path, key = source, "15:C"
            start = "smiles " + source[len("smiles:"):]
        else:
            if source.endswith(".mvm"):
                path = os.path.join(LIB, source)
            else:
                path = os.path.join(work, source + ".mvm")
                writeMvm(path, name, build(source))
            n, sym = firstAtom(path)
            key = "%d:%s" % (n, sym)
            start = "import " + path
        out.append((c, path, key))
        # "wait 100" starts each compound's part of the log.
        lines += ["wait 100", start, "wait 1000", "drawn", "wait 101", "coords",
                  "charge %d" % charge, "mult %d" % (uhf + 1)]
        for i in range(CLEANS):
            lines += ["clean"]
            if i == 0:
                lines += ["wait 102", "coords"]
            lines += ["undolabel", "undo", "wait 300"]
        lines += ["refine", "wait 103", "coords", "undolabel", "undo", "wait 300",
                  "undo", "wait 1000", "drawn"]
    return out, lines + ["quit"]


WRAPPER = r"""#!/bin/bash
# Logs what the Builder passed; runs ecce-se with the compound's charge and uhf.
orig="$*"
n=$(head -1 in.xyz | tr -d ' \r')
s=$(awk 'NR==3{print $1}' in.xyz)
row=$(awk -v k="$n:$s" '$1==k{print $2, $3}' '%(table)s')
args=("$@")
if [ -n "$row" ]; then
  set -- $row
  for i in "${!args[@]}"; do
    case "${args[$i]}" in
      --chrg) args[$((i+1))]=$1 ;;
      --uhf) args[$((i+1))]=$2 ;;
    esac
  done
fi
echo "REFINEARGS key=$n:$s builder=[$orig] used=[${args[*]}]" >> '%(log)s'
timeout 280 '%(se)s' "${args[@]}"
rc=$?
echo "REFINERC key=$n:$s rc=$rc" >> '%(log)s'
exit $rc
"""


def coordBlocks(part):
    """{tag: [(symbol, xyz)]} of the coords printed after 'wait 10N'."""
    blocks = {}
    tag = None
    for line in part.splitlines():
        m = re.match(r"ECCE_BUILDER_SCRIPT: wait (10[123]):", line)
        if m:
            tag = m.group(1)
            blocks[tag] = []
            continue
        if line.startswith("ECCE_BUILDER_SCRIPT: coords"):
            tag = None
            continue
        m = re.match(r"BUILDER: atom \d+ (\S+) (\S+) (\S+) (\S+)", line)
        if m and tag:
            blocks[tag].append((m.group(1), [float(m.group(i)) for i in (2, 3, 4)]))
    return blocks


def ml(atoms, metal, ligand, n):
    """Mean of the n nearest ligand distances over every metal atom."""
    if not atoms:
        return None
    ds = []
    for s1, p in atoms:
        if s1 != metal:
            continue
        near = sorted(math.dist(p, q) for s2, q in atoms if s2 == ligand)
        ds += near[:n]
    return sum(ds) / len(ds) if ds else None


def ferroceneExtras(atoms):
    """Fe-C mean (min-max), Cp C-C mean, angle between the ring planes."""
    if not atoms:
        return "-"
    fe = [p for s, p in atoms if s == "Fe"]
    cs = [p for s, p in atoms if s == "C"]
    if len(fe) != 1 or len(cs) != 10:
        return "not Fe + 10 C"
    fec = [math.dist(fe[0], p) for p in cs]
    cc = []
    for p in cs:
        cc += sorted(math.dist(p, q) for q in cs if q is not p)[:2]
    # Rings: carbons joined by C-C under 1.7 A.
    rings, left = [], list(range(10))
    while left:
        ring, grow = [left.pop(0)], 0
        while grow < len(ring):
            for j in list(left):
                if math.dist(cs[ring[grow]], cs[j]) < 1.7:
                    ring.append(j)
                    left.remove(j)
            grow += 1
        rings.append(ring)
    angle = "-"
    if len(rings) == 2 and all(len(r) == 5 for r in rings):
        normals = []
        for r in rings:
            pts = [cs[i] for i in r]
            cen = [sum(p[k] for p in pts) / 5 for k in range(3)]
            a = lin((1, pts[0]), (-1, cen))
            best = max((cross(a, lin((1, p), (-1, cen))) for p in pts[1:]),
                       key=lambda v: sum(c * c for c in v))
            normals.append(unit(best))
        dot = abs(sum(normals[0][k] * normals[1][k] for k in range(3)))
        angle = "%.1f deg" % math.degrees(math.acos(min(1.0, dot)))
    else:
        angle = "rings not found (%s)" % [len(r) for r in rings]
    return "Fe-C %.3f (%.3f-%.3f), Cp C-C %.3f, ring planes %s" % (
        sum(fec) / 10, min(fec), max(fec), sum(cc) / len(cc), angle)


def acacExtras(atoms):
    """C=O and C(central)-C(carbonyl) of CH3C(=O)CH2C(=O)CH3."""
    if not atoms:
        return "-"
    cs = [p for s, p in atoms if s == "C"]
    os_ = [p for s, p in atoms if s == "O"]
    if len(cs) != 5 or len(os_) != 2:
        return "not C5 O2"
    carbonyl = [min(cs, key=lambda p: math.dist(p, o)) for o in os_]
    co = [math.dist(o, c) for o, c in zip(os_, carbonyl)]
    rest = [p for p in cs if not any(p is c for c in carbonyl)]
    central = min(rest, key=lambda p: math.dist(p, carbonyl[0]) + math.dist(p, carbonyl[1]))
    ccc = [math.dist(central, c) for c in carbonyl]
    return "C=O %.3f %.3f, C(central)-C %.3f %.3f" % (co[0], co[1], ccc[0], ccc[1])


def fmt(v):
    return "-" if v is None else "%.3f" % v


# Pyykkoe-Atsumi single-bond covalent radii (A), Z = 1..86.
RCOV = [0.32, 0.46, 1.33, 1.02, 0.85, 0.75, 0.71, 0.63, 0.64, 0.67, 1.55, 1.39,
        1.26, 1.16, 1.11, 1.03, 0.99, 0.96, 1.96, 1.71, 1.48, 1.36, 1.34, 1.22,
        1.19, 1.16, 1.11, 1.10, 1.12, 1.18, 1.24, 1.21, 1.21, 1.16, 1.14, 1.17,
        2.10, 1.85, 1.63, 1.54, 1.47, 1.38, 1.28, 1.25, 1.25, 1.20, 1.28, 1.36,
        1.42, 1.40, 1.40, 1.36, 1.33, 1.31, 2.32, 1.96, 1.80, 1.63, 1.76, 1.74,
        1.73, 1.72, 1.68, 1.69, 1.68, 1.67, 1.66, 1.65, 1.64, 1.70, 1.62, 1.52,
        1.46, 1.37, 1.31, 1.29, 1.22, 1.23, 1.24, 1.33, 1.44, 1.44, 1.51, 1.45,
        1.47, 1.42]
SYMBOLS = ("H He Li Be B C N O F Ne Na Mg Al Si P S Cl Ar K Ca Sc Ti V Cr Mn Fe "
           "Co Ni Cu Zn Ga Ge As Se Br Kr Rb Sr Y Zr Nb Mo Tc Ru Rh Pd Ag Cd In Sn "
           "Sb Te I Xe Cs Ba La Ce Pr Nd Pm Sm Eu Gd Tb Dy Ho Er Tm Yb Lu Hf Ta W "
           "Re Os Ir Pt Au Hg Tl Pb Bi Po At Rn").split()
GROUP = {}
for _g, _zs in ((1, (3, 11, 19, 37, 55)), (2, (4, 12, 20, 38, 56)),
                (13, (5, 13, 31, 49, 81)), (14, (6, 14, 32, 50, 82)),
                (15, (7, 15, 33, 51, 83)), (16, (8, 16, 34, 52, 84)),
                (17, (9, 17, 35, 53, 85)), (18, (2, 10, 18, 36, 54, 86))):
    for _z in _zs:
        GROUP[_z] = _g
TD = [unit(v) for v in ([1, 1, 1], [1, -1, -1], [-1, 1, -1], [-1, -1, 1])]


def sweepSpecies(z):
    """(label, [(symbol, xyz)], charge) for element z."""
    x = SYMBOLS[z - 1]
    r = RCOV[z - 1] + 0.32
    g = GROUP.get(z)
    o = [0.0, 0.0, 0.0]
    if z == 1:
        return "H2", [("H", o), ("H", [0, 0, 0.74])], 0
    if g == 18:
        return x + "H+", [(x, o), ("H", [0, 0, r])], 1
    if g == 2:
        dirs = [[0, 0, 1], [0, 0, -1]]
    elif g == 13:
        dirs = [[math.cos(a), math.sin(a), 0] for a in (0, 2 * math.pi / 3, 4 * math.pi / 3)]
    elif g == 14:
        dirs = TD
    elif g == 15:
        dirs = TD[:3]
    elif g == 16:
        dirs = TD[:2]
    else:                      # groups 1 and 17, d and f elements
        dirs = [[0, 0, 1]]
    label = x + ("H%d" % len(dirs) if len(dirs) > 1 else "H")
    if g == 17:
        label = "H" + x
    return label, [(x, o)] + [("H", lin((r, d))) for d in dirs], 0


def runSe(se, work, atoms, charge, uhf):
    """(rc or 'timeout', seconds, stdout, stderr); uhf None: not given."""
    path = os.path.join(work, "in.xyz")
    with open(path, "w") as f:
        f.write("%d\nsweep\n" % len(atoms))
        for s, p in atoms:
            f.write("%s %.6f %.6f %.6f\n" % (s, p[0], p[1], p[2]))
    cmd = [se, "in.xyz", "--opt", "--chrg", str(charge)]
    if uhf is not None:
        cmd += ["--uhf", str(uhf)]
    cmd += ["--xyz", "out.xyz"]
    t = time.time()
    try:
        p = subprocess.run(cmd, cwd=work, capture_output=True, text=True,
                           timeout=SWEEP_LIMIT)
        return p.returncode, time.time() - t, p.stdout, p.stderr
    except subprocess.TimeoutExpired:
        return "timeout", time.time() - t, "", ""


def sweep(se, work, say):
    os.makedirs(work, exist_ok=True)
    bad = []
    for z in range(1, 87):
        label, atoms, charge = sweepSpecies(z)
        electrons = sum(SYMBOLS.index(s) + 1 for s, _p in atoms) - charge
        uhf = electrons % 2
        rc, secs, out, err = runSe(se, work, atoms, charge, uhf)
        note = (err.strip().splitlines() or [""])[-1][:120]
        if rc == 0:
            status = "ok"
        elif rc == 2:
            status = "not_converged"
        elif rc == "timeout":
            status = "timeout"
        else:
            status = "error"
        if rc == 1 and "do not fit" in err:
            rc2, secs2, _o2, err2 = runSe(se, work, atoms, charge, None)
            note += " | without --uhf: rc=%s %.1f s %s" % (
                rc2, secs2, (err2.strip().splitlines() or [""])[-1][:80])
        steps = re.findall(r"opt_evaluations (\d+)", out)
        say("SWEEP %d %s %s chrg=%d uhf=%d rc=%s %.2f s %s steps=%s %s"
            % (z, SYMBOLS[z - 1], label, charge, uhf, rc, secs, status,
               steps[-1] if steps else "-", note))
        if status != "ok":
            bad.append("%s(%s)" % (SYMBOLS[z - 1], status))
    say("SWEEP elements not ok: " + (", ".join(bad) if bad else "none"))


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", default=os.path.join(REPO, "build-cmake"))
    ap.add_argument("--se", help="the ecce-se program")
    ap.add_argument("--keep", action="store_true")
    ap.add_argument("--dry", action="store_true")
    args = ap.parse_args()
    if args.dry:
        work = os.path.join(os.environ.get("TMPDIR", "/tmp"), "refine-table-dry")
        os.makedirs(work, exist_ok=True)
        table, lines = prepare(work)
        for c, path, key in table:
            print(key, c[0], path, [p for p in c[4]])
        print("\n".join(lines))
        for z in range(1, 87):
            label, atoms, charge = sweepSpecies(z)
            print(z, label, charge, len(atoms))
        return 0

    sys.path.insert(0, HERE)
    sys.path.insert(0, os.path.join(REPO, "tests", "launch"))
    import builder_overlay_test as bo
    import builder_refine_test as br
    import harness
    import refine_timing_test as rt
    from harness import say

    build = os.path.abspath(args.build)
    if not shutil.which("Xvfb"):
        harness.skip("Xvfb is not installed")
    harness.prerequisites(build, ())
    if not os.access(os.path.join(build, "builder"), os.X_OK):
        harness.skip("builder is not built in %s" % build)
    se = br.findSe(build, args.se)
    if not se:
        harness.skip("ecce-se is not built in %s" % build)
    import xdisplay

    s = harness.Session(build, "refinetable", {}, local=True, keep=args.keep)
    for exe in bo.GUI:
        harness.link(os.path.join(build, exe), os.path.join(s.home, "bin", exe))
    work = os.path.join(s.state, "table")
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    table, lines = prepare(work)
    keys = os.path.join(work, "keys")
    with open(keys, "w") as f:
        for c, _path, key in table:
            f.write("%s %d %d\n" % (key, c[2], c[3]))
    argsLog = os.path.join(work, "refine-args.log")
    wrapper = os.path.join(s.home, "bin", "ecce-se")
    if os.path.lexists(wrapper):
        os.unlink(wrapper)
    with open(wrapper, "w") as f:
        f.write(WRAPPER % {"table": keys, "log": argsLog, "se": os.path.abspath(se)})
    os.chmod(wrapper, 0o755)
    wrappers = os.path.join(s.state, "wrappers")
    shutil.rmtree(wrappers, ignore_errors=True)
    shutil.copytree(os.path.join(build, "wrappers"), wrappers)
    for entry in os.listdir(wrappers):
        os.chmod(os.path.join(wrappers, entry), 0o755)
    display = None
    text = ""
    try:
        if not s.services(True):
            say("FAILED: services did not come up")
            return 1
        xdisplay.SCREEN = "1366x768x24"
        display = xdisplay.Display().__enter__()
        env = s.env({"DISPLAY": display.name, "GTK_THEME": "Adwaita",
                     "PATH": wrappers + os.pathsep + s.env()["PATH"]})
        started = time.time()
        text = rt.runBuilder(s, env, wrappers, lines)
        say("Builder session: %.0f s" % (time.time() - started))
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()

    passed = open(argsLog, errors="replace").read() if os.path.exists(argsLog) else ""
    say("---- what the Builder passed to the optimiser, and what was run ----")
    say(passed.rstrip() or "(the optimiser was never started)")
    parts = re.split(r"ECCE_BUILDER_SCRIPT: wait 100:", text)[1:]
    if len(parts) != len(COMPOUNDS):
        say("NOTE: %d of %d compounds ran" % (len(parts), len(COMPOUNDS)))
    for (c, _path, key), part in zip(table, parts):
        name, pairs, lit = c[0], c[4], c[5]
        drawn = re.findall(r"BUILDER: drawn.* total=\d+ of (\d+)", part)
        clean = [float(v) for v in re.findall(r"BUILDER: cleantime (\S+)", part)]
        refine = re.findall(r"BUILDER: refinetime (\S+) steps=(\d+)", part)
        outcome = re.findall(r"BUILDER: refine (\w+) ?(.*)", part)
        setLines = re.findall(r"ECCE_BUILDER_SCRIPT: ((?:charge|mult) -?\d+: .*)", part)
        notes = re.findall(r"BUILDER: (?:message|statusbar): (.*)", part)
        status = outcome[0][0] if outcome else "none"
        if status == "applied" and "not fully converged" in outcome[0][1]:
            status = "applied, not fully converged"
        blocks = coordBlocks(part)
        dist = []
        for metal, ligand, n in pairs:
            after = blocks.get("103") if status.startswith("applied") else None
            dist.append("%s-%s %s/%s/%s" % (
                metal, ligand, fmt(ml(blocks.get("101"), metal, ligand, n)),
                fmt(ml(blocks.get("102"), metal, ligand, n)),
                fmt(ml(after, metal, ligand, n))))
        clean.sort()
        say("TABLE %s key=%s atoms=%s clean=%s (min %s max %s) refine=%s steps=%s "
            "status=%s | start/clean/refine %s | lit %s"
            % (name, key, drawn[0] if drawn else "?",
               fmt(clean[len(clean) // 2]) if clean else "-",
               fmt(clean[0]) if clean else "-", fmt(clean[-1]) if clean else "-",
               refine[0][0] if refine else "-", refine[0][1] if refine else "-",
               status, "; ".join(dist), lit))
        extra = c[6] if len(c) > 6 else None
        if extra:
            fn = ferroceneExtras if extra == "fc" else acacExtras
            after = blocks.get("103") if status.startswith("applied") else None
            for tag, what in (("101", "start"), ("102", "clean"), ("103", "refine")):
                say("      %s: %s" % (what, fn(blocks.get(tag) if tag != "103" else after)))
        if outcome and not status.startswith("applied"):
            say("      refine message: %s" % outcome[0][1])
        say("      builder charge/mult: %s" % " | ".join(setLines))
        for note in notes[:3]:
            say("      note: %s" % note[:300])
    sweep(se, os.path.join(s.state, "sweep"), say)
    say("PASSED (a measurement)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
