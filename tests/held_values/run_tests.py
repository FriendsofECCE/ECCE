#!/usr/bin/env python3
"""What the Builder's Geometry Constraints hold is held (#1514).  Each program gets
the input that scripts/parsers/ai.<code> writes, from a structure with other
values, and its last structure is measured.  A program accepts a hold it then
ignores, so only its answer counts; a program that is not installed is skipped.

run_tests.py [code ...] [--case NAME] [--table] [--keep DIR]"""
import math, os, re, shutil, subprocess, sys, tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), os.pardir, os.pardir))
PARSERS = os.path.join(ROOT, "scripts", "parsers")

# HOOH, far from its minimum in every coordinate that is held: O-O 1.50, O-H 1.02.
HOOH = [("O", 0.0, 0.0, 0.0), ("O", 0.0, 0.0, 1.50), ("H", 0.95, 0.0, -0.371),
        ("H", 0.475, 0.8227, 1.871)]
# The same with a dummy atom second, so that every later number shifts.
HOXOH = HOOH[:1] + [("X", 2.5, -2.5, 0.7)] + HOOH[1:]
HCN = [("C", 0.0, 0.0, 0.0), ("N", 0.0, 0.0, 1.20), ("H", 0.25, 0.0, -1.08)]
STRAIGHT = HCN[:2] + [("H", 0.0, 0.0, -1.08)]


# What only one program has a setting for.
ONLY = {"straight angle": ("nwchem", "orca"), "straight already": ("ecceqm", "orca"),
        # ORCA with UseSym stops when a hold breaks the symmetry
        "symmetry on, one O-H": ("ecceqm", "gauss16", "nwchem"),
        "symmetry on, one O fixed": ("ecceqm", "gauss16", "nwchem"),
        # NWChem stops with "cartesian constraints+internals"; ECCE's Verify says so before
        "fixed and distance": ("ecceqm", "gauss16", "orca"), "no internal coordinates": ("nwchem",), "stepper": ("nwchem",),
        "line search": ("nwchem",), "beside a scan": ("ecceqm", "gauss16", "orca"),
        # ECCE-QM.edml: a GeoVib run does not use them, and the editor says so
        "with frequencies": ("gauss16", "nwchem", "orca")}


def con(kind, group, value=None, scan=None):
    v = "" if value is None else "  <Value>%s</Value>\n" % value
    if scan:
        v += '  <Scan steps="%d" step="%s"/>\n' % scan
    return '<Constraint type="%s">\n  <Group>%s</Group>\n%s</Constraint>\n' % (
        kind, " ".join(map(str, group)), v)


def fixed(*atoms):
    return [("fixed", (a,), None) for a in atoms]


# name: (atoms, holds, more parameters)
CASES = {
    "distance": (HOOH, [("bond", (0, 1), 1.60)], ""),
    "angle": (HOOH, [("angle", (2, 0, 1), 120.0)], ""),
    "dihedral": (HOOH, [("torsion", (2, 0, 1, 3), 40.0)], ""),
    "negative dihedral": (HOOH, [("torsion", (2, 0, 1, 3), -60.0)], ""),
    "dihedral 180": (HOOH, [("torsion", (2, 0, 1, 3), 180.0)], ""),
    "own value": (HOOH, [("bond", (0, 1), 1.5)], ""),
    "last atom": (HOOH, [("bond", (1, 3), 1.10)], ""),
    "two": (HOOH, [("bond", (0, 1), 1.60), ("torsion", (2, 0, 1, 3), 40.0)], ""),
    "three": (HOOH, [("angle", (0, 1, 3), 115.0), ("bond", (0, 2), 1.05),
                     ("torsion", (3, 1, 0, 2), 70.0)], ""),
    "not bonded": (HOOH, [("bond", (2, 3), 2.60)], ""),
    # The other two stop with a message when an angle goes to 180.
    "straight angle": (HCN, [("angle", (2, 0, 1), 180.0)], ""),
    "straight already": (STRAIGHT, [("angle", (2, 0, 1), 180.0), ("bond", (0, 1), 1.25)], ""),
    "dummy before": (HOXOH, [("bond", (0, 2), 1.60)], ""),
    "fixed atoms": (HOOH, fixed(0, 1, 2), ""),
    "fixed, dummy before": (HOXOH, fixed(0, 2, 3), ""),
    "fixed and distance": (HOOH, fixed(0) + [("bond", (0, 1), 1.60)], ""),
    "symmetry on": (HOOH, [("torsion", (2, 0, 1, 3), 40.0)],
                    "ES.Theory.UseSymmetry: 1\nSymmetry: C2\n"),
    "symmetry on, one O-H": (HOOH, [("bond", (0, 2), 1.10)],
                             "ES.Theory.UseSymmetry: 1\nSymmetry: C2\n"),
    "symmetry on, one O fixed": (HOOH, fixed(0, 2), "ES.Theory.UseSymmetry: 1\nSymmetry: C2\n"),
    "no internal coordinates": (HOOH, [("bond", (0, 1), 1.60)], "ES.Theory.UseAutoZ: 0\n"),
    "stepper": (HOOH, [("bond", (0, 1), 1.60)], "GeomOpt.SearchAlgorithm: NWChem Stepper\n"),
    "line search": (HOOH, [("bond", (0, 1), 1.60)], "GeomOpt.SearchAlgorithm: other\n"),
    "beside a scan": (HOOH, [("torsion", (2, 0, 1, 3), 60.0, (2, 10.0)), ("bond", (0, 1), 1.60)], ""),
    "with frequencies": (HOOH, [("bond", (0, 1), 1.60)], "RunType: GeoVib\n"),
}
SCF = "Category: SCF\nTheory: RHF\nRunType: Geometry\nCharge: 0\nChemSys.Multiplicity: 1\n"


def measure(xyz, group):
    sub = lambda a, b: [x - y for x, y in zip(a, b)]
    dot = lambda a, b: sum(x * y for x, y in zip(a, b))
    cross = lambda a, b: [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]
    p = [xyz[g] for g in group]
    if len(p) == 2:
        return math.dist(*p)
    if len(p) == 3:
        u, v = sub(p[0], p[1]), sub(p[2], p[1])
        return math.degrees(math.atan2(math.hypot(*cross(u, v)), dot(u, v)))
    b1, b2, b3 = sub(p[1], p[0]), sub(p[2], p[1]), sub(p[3], p[2])
    n1, n2 = cross(b1, b2), cross(b2, b3)
    return math.degrees(math.atan2(dot(b1, n2) * math.hypot(*b2), dot(n1, n2)))


def rows(text, first):
    """The coordinates (last three columns) of a table that begins at first."""
    out = []
    for line in text[first:].split("\n"):
        m = re.search(r"((?:\s+-?\d+\.\d+){3})\s*$", line)
        if m:
            out.append([float(x) for x in m[1].split()])
        elif out:
            break
    return out


def after(text, title):
    at = text.rfind(title)
    return rows(text, text.index("\n", at)) if at >= 0 else []


def run_gauss(exe, work, text):
    root = os.path.dirname(os.path.dirname(exe))
    env = dict(os.environ, GAUSS_SCRDIR=work, GAUSS_EXEDIR=os.path.dirname(exe), g16root=root)
    return subprocess.run([exe], input=text, cwd=work, env=env, capture_output=True, text=True).stdout


def run_file(exe, work, text):
    with open(os.path.join(work, "job.inp"), "w") as f:
        f.write(text)
    env = dict(os.environ, OMP_NUM_THREADS="1")
    p = subprocess.run([exe, "job.inp"], cwd=work, env=env, capture_output=True, text=True)
    return p.stdout + p.stderr


def sto3g():
    """ECCE-QM gets its basis set as numbers: STO-3G from its three Gaussians and the zetas."""
    one = list(zip((2.227660584, 0.405771156, 0.109818036), (0.154328967, 0.535328142, 0.444634542)))
    two = (0.994203, 0.231031, 0.0751386)
    s2, p2 = (-0.099967229, 0.399512826, 0.700115469), (0.155916275, 0.607683719, 0.391957393)
    out = "basis custom\nbasis_data\n"
    for el, z1, z2 in (("H", 1.24, 0), ("C", 5.67, 1.72), ("N", 6.67, 1.95), ("O", 7.66, 2.25)):
        shells = [("S", z1, one)] + ([("S", z2, list(zip(two, s2))), ("P", z2, list(zip(two, p2)))] if z2 else [])
        for kind, z, rows in shells:
            out += "shell %s %s\n" % (el, kind) + "".join("  %.10g %.10g\n" % (a * z * z, c) for a, c in rows)
    return out + "end\n"


GAUSS = ("/opt/gaussian/g16/g16",)
# code: template, basis file, places of the program besides PATH, how it runs, last structure, the word for converged
CODES = {
    "gauss16": ("g16.tpl", "useRouteCard STO-3G\n", "g16", GAUSS, run_gauss,
                lambda o: after(o, "Input orientation:") if o.rfind("Input orientation:") > o.rfind("Standard orientation:")
                else after(o, "Standard orientation:"), "Stationary point found"),
    "orca": ("orca.tpl", "useRouteCard STO-3G\n", "orca",
             ("/opt/orca/orca_6_1_1_linux_x86-64_shared_openmpi418_nodmrg/orca",), run_file,
             lambda o: after(o, "CARTESIAN COORDINATES (ANGSTROEM)"),
             "OPTIMIZATION HAS CONVERGED"),
    "nwchem": ("nwch.tpl", 'basis "ao basis" cartesian print\n* library "sto-3g"\nEND\n', "nwchem", (),
               run_file, lambda o: after(o, "Output coordinates in angstroms"), "Optimization converged"),
    "ecceqm": ("ecceqm.tpl", sto3g(), "ecce-qm", (), run_file, lambda o: after(o, "begin geometry"), "end_of_output"),
}


def deck(code, atoms, holds, more, tpl=None, basis=""):
    work = tempfile.mkdtemp(prefix="ecce-held-")
    try:
        shutil.copy(os.path.join(PARSERS, tpl or CODES[code][0]), os.path.join(work, "t.tpl"))
        param = SCF.replace("RHF", "HF") if code == "ecceqm" else SCF
        for line in more.splitlines():
            key = line.split(":")[0]
            param = re.sub(r"(?m)^%s:.*\n" % re.escape(key), "", param) + line + "\n"
        for ext, text in (
                ("frag", "# frag\nnum_atoms: %d\ntitle: held\natom_info: symbol\natom_list:\n%s" % (
                    len(atoms), "".join("%s %s %s %s\n" % a for a in atoms))),
                ("basis", (CODES[code][1] if code in CODES else basis) or ""),
                ("con", "<GeomConstraintModel>\n%s</GeomConstraintModel>\n" % "".join(con(*h) for h in holds)),
                ("param", param)):
            with open(os.path.join(work, "w." + ext), "w") as f:
                f.write(text)
        p = subprocess.run([sys.executable, os.path.join(PARSERS, "ai." + code), "-p", "-f", "-b", "-c",
                            "-n", "w", "-t", "t.tpl"], cwd=work, env=dict(os.environ, ECCE_HOME=ROOT),
                           capture_output=True, text=True)
        if p.returncode:
            raise RuntimeError(p.stderr)
        with open(os.path.join(work, "t.tpl")) as f:
            return f.read()
    finally:
        shutil.rmtree(work, ignore_errors=True)


def asked(atoms, holds):
    """(what, atoms, value) for every hold; fixed atoms keep their distances."""
    xyz = [a[1:] for a in atoms]
    still = [h[1][0] for h in holds if h[0] == "fixed"]
    out = [(h[0], h[1], h[2]) for h in holds if h[0] != "fixed" and len(h) < 4]
    return out + [("fixed", (a, b), measure(xyz, (a, b)))
                  for i, a in enumerate(still) for b in still[i + 1:]]


def off(got, want, n):
    d = abs(got - want)
    return min(d, 360 - d) if n == 4 else d


def runnable(path):
    """An executable that is the program: Debian and Ubuntu desktops have the GNOME
    screen reader, a Python script, at /usr/bin/orca, and it gives no output."""
    if not path or not os.access(path, os.X_OK):
        return False
    with open(path, "rb") as f:
        first = f.readline(200)
    return not (first.startswith(b"#!") and b"python" in first)


def main():
    args, keep, only, table = sys.argv[1:], None, None, False
    if "--keep" in args:
        i = args.index("--keep"); keep = args[i + 1]; del args[i:i + 2]
    if "--case" in args:
        i = args.index("--case"); only = args[i + 1]; del args[i:i + 2]
    if "--table" in args:
        table = True; args.remove("--table")
    fails = 0
    for code in args or CODES:
        _, _, name, places, run, last, done = CODES[code]
        exe = next((p for p in (shutil.which(name),) + places if runnable(p)), None)
        if exe is None:
            print("skip %s is not installed: whether it holds values is not asked" % name)
            continue
        for case, (atoms, holds, more) in CASES.items():
            if (only and case != only) or code not in ONLY.get(case, CODES):
                continue
            text = deck(code, atoms, holds, more)
            work = tempfile.mkdtemp(prefix="ecce-held-")
            try:
                out = run(exe, work, text)
            finally:
                shutil.rmtree(work, ignore_errors=True)
            if keep:
                base = os.path.join(keep, code + "-" + re.sub(r"\W+", "_", case))
                with open(base + ".in", "w") as f:
                    f.write(text)
                with open(base + ".out", "w") as f:
                    f.write(out)
            xyz = last(out) if done in out else []
            real = [i for i, a in enumerate(atoms) if a[0] != "X"]
            if len(xyz) == len(real):      # tables without the dummy atoms
                xyz = [xyz[real.index(i)] if i in real else None for i in range(len(atoms))]
            for kind, group, want in asked(atoms, holds):
                got = measure(xyz, group) if len(xyz) == len(atoms) else None
                ok = got is not None and off(got, want, len(group)) < (0.002 if len(group) == 2 else 0.1)
                fails += not ok
                line = (name, case, "%s %s" % (kind, "-".join(str(g + 1) for g in group)), "%.3f" % want,
                        "no result" if got is None else "%.3f" % got, "yes" if ok else "NO")
                print("| %s |" % " | ".join(line) if table else "%-4s %s" % ("ok" if ok else "FAIL", "  ".join(line)))
                sys.stdout.flush()
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
