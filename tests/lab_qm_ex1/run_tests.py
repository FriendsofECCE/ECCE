#!/usr/bin/env python3
"""Exercise 1 of the QM lab (Diels-Alder, #564): every step set up through the
real input generators (ai.gauss16, ai.orca) for Gaussian 16 and ORCA, from the
shipped butadiene / Diels-Alder examples.  Nothing is run; the decks are
checked for keywords and atom order.  A step ECCE cannot do is an expected
failure citing its issue: it turns into a FAIL when the gap is fixed, so the
marker gets removed.  The GUI hooks (scancalc, irccalc) are covered by
apps_scan_panel and apps_irc_panel; the QST3/NEB pickers by apps_calced_qst/neb.
"""
import math, os, re, shutil, subprocess, sys, tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), os.pardir, os.pardir))
PARSERS = os.path.join(ROOT, "scripts", "parsers")
EX = os.path.join(ROOT, "data/client/examples/organic/reactions")
fails = 0


def check(ok, what):
    global fails
    print("  %s %s" % ("ok  " if ok else "FAIL", what))
    fails += not ok


def xfail(gap_present, issue, what):
    """gap_present is True while the gap exists."""
    global fails
    if gap_present:
        print("  xfail #%s %s" % (issue, what))
    else:
        print("  FAIL (gap closed, remove the marker) #%s %s" % (issue, what))
        fails += 1


# ---- structures ------------------------------------------------------------
def inp_atoms(path):
    out, on = [], False
    for l in open(path):
        if l.startswith("* xyz"):
            on = True
        elif l.startswith("*"):
            on = False
        elif on and l.split():
            f = l.split()
            out.append((f[0], [float(x) for x in f[1:4]]))
    return out


def out_atoms(path):
    """Last CARTESIAN COORDINATES (ANGSTROEM) block of an ORCA output."""
    lines = open(path, errors="replace").read().splitlines()
    i = max(k for k, l in enumerate(lines) if l.startswith("CARTESIAN COORDINATES (ANGSTROEM)"))
    atoms = []
    for l in lines[i + 2:]:
        f = l.split()
        if len(f) != 4:
            break
        atoms.append((f[0], [float(x) for x in f[1:]]))
    return atoms


def trj_frames(path):
    ls = open(path).read().splitlines()
    frames, i = [], 0
    while i < len(ls):
        n = int(ls[i].split()[0])
        frames.append([(l.split()[0], [float(x) for x in l.split()[1:4]])
                       for l in ls[i + 2:i + 2 + n]])
        i += n + 2
    return frames


def dihedral(p0, p1, p2, p3):
    def sub(a, b): return [x - y for x, y in zip(a, b)]
    def cross(a, b): return [a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0]]
    def dot(a, b): return sum(x*y for x, y in zip(a, b))
    b1, b2, b3 = sub(p1, p0), sub(p2, p1), sub(p3, p2)
    n1, n2 = cross(b1, b2), cross(b2, b3)
    m = cross(n1, [x / math.sqrt(dot(b2, b2)) for x in b2])
    return math.degrees(math.atan2(dot(m, n2), dot(n1, n2)))


def rotate_dihedral(atoms, i, j, k, l, angle):
    """Set the i-j-k-l dihedral by turning the atoms on the l side of j-k."""
    pos = [a[1] for a in atoms]
    ax = [pos[k][x] - pos[j][x] for x in range(3)]
    nrm = math.sqrt(sum(x * x for x in ax))
    ax = [x / nrm for x in ax]
    # atoms bonded (within 1.7 A) to l, transitively, not crossing k
    side, todo = {l}, [l]
    while todo:
        a = todo.pop()
        for b in range(len(pos)):
            if b not in side and b != k and math.dist(pos[a], pos[b]) < 1.7:
                side.add(b); todo.append(b)
    t0 = math.radians(angle - dihedral(pos[i], pos[j], pos[k], pos[l]))
    best = None
    for t in (t0, -t0):
        r = _turn(atoms, pos, side, ax, k, t)
        err = abs((dihedral(*[r[n][1] for n in (i, j, k, l)]) - angle + 180) % 360 - 180)
        if best is None or err < best[0]:
            best = (err, r)
    return best[1]


def _turn(atoms, pos, side, ax, k, t):
    c, s = math.cos(t), math.sin(t)
    out = []
    for n, (e, p) in enumerate(atoms):
        if n in side:
            v = [p[x] - pos[k][x] for x in range(3)]
            d = sum(a * b for a, b in zip(ax, v))
            cr = [ax[1]*v[2]-ax[2]*v[1], ax[2]*v[0]-ax[0]*v[2], ax[0]*v[1]-ax[1]*v[0]]
            v = [v[x]*c + cr[x]*s + ax[x]*d*(1-c) for x in range(3)]
            p = [pos[k][x] + v[x] for x in range(3)]
        out.append((e, p))
    return out


# ---- generators ------------------------------------------------------------
def frag_text(title, atoms):
    return ("# frag\nnum_atoms: %d\ntitle: %s\natom_info: symbol\natom_list:\n" % (len(atoms), title)
            + "".join("%s %.8f %.8f %.8f\n" % ((e,) + tuple(c)) for e, c in atoms))


def gen(code, runtype, atoms, params="", con="", qst=(), neb=()):
    """The deck ECCE writes.  qst: [(title, atoms)] for the 2nd/3rd
    structure (G16); neb: [(file, atoms)] for ORCA."""
    work = tempfile.mkdtemp(prefix="ecce-lab1-")
    try:
        tpl = "g16.tpl" if code == "g16" else "orca.tpl"
        shutil.copy(os.path.join(PARSERS, tpl), os.path.join(work, "t.tpl"))
        open(os.path.join(work, "w.frag"), "w").write(frag_text("lab", atoms))
        for n, (title, a) in enumerate(qst):
            open(os.path.join(work, "w.qst%d.frag" % (n + 1)), "w").write(frag_text(title, a))
        for name, a in neb:
            open(os.path.join(work, name), "w").write(
                "%d\nx\n" % len(a) + "".join("%s %.8f %.8f %.8f\n" % ((e,) + tuple(c)) for e, c in a))
        open(os.path.join(work, "w.basis"), "w").write(
            "useRouteCard " + ("6-31G*" if code == "g16" else "def2-SVP") + "\n")
        flag = ["-c"] if con else []
        if con:
            open(os.path.join(work, "w.con"), "w").write(
                "<GeomConstraintModel>\n" + con + "</GeomConstraintModel>\n")
        open(os.path.join(work, "w.param"), "w").write(
            "Category: SCF\nTheory: RHF\nRunType: %s\nCharge: 0\nChemSys.Multiplicity: 1\n%s"
            % (runtype, params))
        p = subprocess.run(["perl" if code == "g16" else "python3", os.path.join(PARSERS, "ai.gauss16" if code == "g16" else "ai.orca"),
                            "-p", "-f", "-b"] + flag + ["-n", "w", "-t", "t.tpl"], cwd=work,
                           env=dict(os.environ, ECCE_HOME=ROOT), capture_output=True, text=True)
        if p.returncode:
            return "GENERATOR ERROR: " + p.stdout + p.stderr
        return open(os.path.join(work, "t.tpl")).read()
    finally:
        shutil.rmtree(work, ignore_errors=True)


def flat(d):
    return " ".join(d.split())


def order(deck_text):
    return [m for m in re.findall(r"^ *([A-Z][a-z]?) +-?\d", deck_text, re.M)]


def main():
    trans = inp_atoms(os.path.join(EX, "orca-butadiene/butadiene.inp"))
    ethene = inp_atoms(os.path.join(EX, "orca-ethylene/ethylene.inp"))
    check(len(trans) == 10 and len(ethene) == 6, "shipped butadiene (10 atoms) and ethene (6) read")
    # The shipped butadiene is the gauche minimum; s-trans is made from it.
    d0 = dihedral(*[trans[i][1] for i in range(4)])
    print("  shipped butadiene C=C-C=C %.0f deg; s-trans built by turning to 180" % d0)
    trans = rotate_dihedral(trans, 0, 1, 2, 3, 180.0)
    check(abs(abs(dihedral(*[trans[i][1] for i in range(4)])) - 180) < 0.5, "s-trans butadiene built")

    print("1. s-trans butadiene Opt+Freq")
    g = gen("g16", "GeoVib", trans)
    check(re.search(r"Opt\b", g) and "Freq" in g and order(g)[:4] == ["C"] * 4, "G16 Opt Freq")
    o = gen("orca", "GeoVib", trans)
    check("Opt Freq" in o, "ORCA Opt Freq")

    print("2. relaxed dihedral scan 36 x 10 deg")
    start = dihedral(*[trans[i][1] for i in range(4)])
    con = ('<Constraint type="torsion">\n  <Group>0 1 2 3</Group>\n  <Value>%.5f</Value>\n'
           '  <Scan steps="36" step="10.0"/>\n</Constraint>\n' % start)
    g = gen("g16", "Geometry", trans, "ES.Theory.UseSymmetry: 0\n", con)
    check("ModRedundant" in g and "D 1 2 3 4 S 36 10.0" in g, "G16 Opt=ModRedundant, D 1 2 3 4 S 36 10.0")
    o = gen("orca", "Geometry", trans, "", con)
    check(re.search(r"Scan D 0 1 2 3 = -?[\d.]+, -?[\d.]+, 37 end", o) is not None,
          "ORCA %geom Scan D 0 1 2 3 ..., 37 points")

    print("3. frequencies at a scan point (90 deg)")
    point = rotate_dihedral(trans, 0, 1, 2, 3, 90.0)
    check(abs(abs(dihedral(*[point[i][1] for i in range(4)])) - 90) < 0.5, "scan point has dihedral 90 deg")
    g = gen("g16", "Vibration", point)
    check(re.search(r"Freq\b", g) and "Opt" not in g.split("\n#")[-1].split("\n")[0], "G16 Freq-only deck at the point")
    o = gen("orca", "Vibration", point)
    check("Freq" in o and "Opt" not in o.split("\n")[0], "ORCA Freq-only deck at the point")

    print("4. s-cis butadiene and ethene, Opt+Freq with charges")
    cis = rotate_dihedral(trans, 0, 1, 2, 3, 0.0)
    check(abs(dihedral(*[cis[i][1] for i in range(4)])) < 0.5, "s-cis built from the s-trans example")
    g = gen("g16", "GeoVib", cis, "ES.Theory.UseNBO: 1\nES.Theory.NBOVersion: NBO 7\n")
    gb = gen("g16", "GeoVib", cis, "ES.Theory.UseNBO: 1\nES.Theory.NBOVersion: Built-in (NBO 3.1)\n")
    check("Pop=(NBO,full)" in gb.replace(" ", "") and "savenbos" not in gb,
          "G16 built-in NBO writes Pop=(NBO,...) without savenbos (#1372)")
    check("Pop=(NBO7,savenbos,full)" in g, "G16 NBO option writes Pop=(NBO7,savenbos,full)")
    g = gen("g16", "GeoVib", ethene, "ES.Theory.UseNBO: 1\n")
    check("Freq" in g and "Pop=" in g, "G16 ethene Opt Freq with a population analysis")
    o = gen("orca", "GeoVib", ethene, "ES.Runtype.ORCA.UseHirshfeld: 1\nES.Runtype.ORCA.UseNBO: 1\n")
    check("Hirshfeld" in o and "NBO" in o, "ORCA ethene charges: Hirshfeld and NBO requested")

    print("5. reactant complex, TS guess, product with one atom numbering; QST3 / NEB-TS")
    frames = trj_frames(os.path.join(EX, "orca-diels_alder_irc/diels_alder_irc_IRC_Full_trj.xyz"))
    ts = out_atoms(os.path.join(EX, "orca-diels_alder_ts/diels_alder_ts.out"))
    react, prod = frames[0], frames[-1]
    sym = lambda a: [e for e, _ in a]
    check(sym(react) == sym(prod) == sym(ts) and len(ts) == 16,
          "reactant, TS and product: same 16 atoms in the same order (IRC ends, optimised TS)")
    g = gen("g16", "Transition State (QST) + Frequencies", react, "", "",
            qst=[("reactant", react), ("product", prod), ("guess", ts)])
    check("Opt=(QST3" in g and "Freq" in g and "NoSymm" in g, "G16 Opt=(QST3,...) Freq NoSymm")
    blocks = re.findall(r"^0 1[^\n]*\n((?: *[A-Z][a-z]? .*\n)+)", g, re.M)
    check(len(blocks) == 3, "three structure blocks (%d)" % len(blocks))
    check(all([l.split()[0] for l in b.splitlines()] == sym(react) for b in blocks),
          "atom order identical in all three blocks")
    titles = re.findall(r"^(Product_product|TS_guess_guess)\s*$", g, re.M)
    check(len(titles) == 2, "product and TS guess carry their own titles (%s)" % titles)
    o = gen("orca", "Transition State (NEB-TS) + Frequencies", react,
            "ES.Runtype.NEB.Images: 8\n", "", neb=[("neb_product.xyz", prod), ("neb_guess.xyz", ts)])
    check("NEB-TS Freq" in o and "neb_product.xyz" in o and "neb_guess.xyz" in o and "Nimages 8" in o,
          "ORCA NEB-TS Freq with product and guess files, 8 images")

    print("6. IRC both directions, 20 points")
    g = gen("g16", "IRC", ts, "ES.Runtype.IRC.MaximumStepsValue: 20\n")
    check("IRC=(calcfc,MaxPoints=20)" in g and "Forward" not in g and "Reverse" not in g,
          "G16 IRC=(calcfc,MaxPoints=20), both directions by default")
    o = gen("orca", "IRC", ts, "ES.Runtype.IRC.MaximumStepsValue: 20\nES.Runtype.IRC.Direction: Both\n")
    check("%irc" in o and "MaxIter 20" in o and "Direction both" in o, "ORCA %irc MaxIter 20, Direction both")

    print("7. thermochemistry H, S, G from a shipped G16 freq output")
    log = open(os.path.join(ROOT, "tests/parsers/fixtures/gaussian-16/h2o_freq_thermo.log"),
               errors="replace").read().splitlines()
    i = next(k for k, l in enumerate(log) if "- Thermochemistry -" in l)
    j = next(k for k in range(i + 1, len(log)) if re.match(r"^ -{60,}\s*$", log[k]))
    p = subprocess.run([sys.executable, os.path.join(PARSERS, "gaussian-16.thermo"),
                        ".", "GeoVib", "SCF", "RHF", "0"], input="\n".join(log[i:j + 1]) + "\n",
                       env=dict(os.environ, PYTHONPATH=PARSERS, ECCE_HOME=ROOT),
                       capture_output=True, text=True)
    for key in ("ENTHALPY", "ENTROPY", "EGIBBS"):
        m = re.search(r"key: %s\n(?:.*\n)*?values:\n(\S+)" % key, p.stdout)
        check(m is not None and abs(float(m.group(1))) > 0, "%s parsed (%s)" % (key, m.group(1) if m else p.stderr[-200:]))

    print("FAILED" if fails else "PASSED")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
