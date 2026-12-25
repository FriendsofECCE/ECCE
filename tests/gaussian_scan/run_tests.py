#!/usr/bin/env python3
"""A scanned constraint (#393) must reach the Gaussian 16 deck as
'D i j k l S <n> <step>' (no value: with one Gaussian drops the scan) with
Opt=ModRedundant.  A held value is two lines, the value and 'F': on one line
Gaussian sets the value and lets it go again.  Where Gaussian 16 is installed
it is asked, for a bond, an angle and a dihedral."""
import os, re, shutil, subprocess, sys, tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), os.pardir, os.pardir))
PARSERS = os.path.join(ROOT, "scripts", "parsers")

CON = """<Constraint type="%s">
  <Group>%s</Group>
  <Value>%s</Value>
%s</Constraint>
"""


def deck(constraint, params=""):
    work = tempfile.mkdtemp(prefix="ecce-gscan-")
    try:
        shutil.copy(os.path.join(PARSERS, "g16.tpl"), os.path.join(work, "t.tpl"))
        open(os.path.join(work, "w.frag"), "w").write(
            "# frag\nnum_atoms: 4\ntitle: h2o2\natom_info: symbol\natom_list:\n"
            "O 0.0 0.73 0.0\nO 0.0 -0.73 0.0\nH 0.85 0.9 0.3\nH -0.85 -0.9 0.3\n")
        open(os.path.join(work, "w.basis"), "w").write("useRouteCard STO-3G\n")
        open(os.path.join(work, "w.con"), "w").write(
            "<GeomConstraintModel>\n" + constraint + "</GeomConstraintModel>\n")
        open(os.path.join(work, "w.param"), "w").write(
            "Category: SCF\nTheory: RHF\nRunType: Geometry\nCharge: 0\n"
            "ChemSys.Multiplicity: 1\n" + params)
        env = dict(os.environ, ECCE_HOME=ROOT)
        p = subprocess.run(["python3", os.path.join(PARSERS, "ai.gauss16"), "-p", "-f",
                            "-b", "-c", "-n", "w", "-t", "t.tpl"], cwd=work, env=env,
                           capture_output=True, text=True)
        if p.returncode:
            raise RuntimeError(p.stderr)
        return open(os.path.join(work, "t.tpl")).read()
    finally:
        shutil.rmtree(work, ignore_errors=True)


def main():
    fails = 0
    cases = [
        (CON % ("torsion", "2 0 1 3", "141.11993", '  <Scan steps="6" step="30.0"/>\n'),
         "D 3 1 2 4 S 6 30.0"),
        (CON % ("bond", "0 1", "1.46", '  <Scan steps="10" step="-0.05"/>\n'),
         "B 1 2 S 10 -0.05"),
        (CON % ("torsion", "2 0 1 3", "141.11993", '  <Scan steps="12" step="30"/>\n'),
         "D 3 1 2 4 S 12 30.0"),
        (CON % ("torsion", "2 0 1 3", "141.11993", ""),
         "D 3 1 2 4 141.11993\nD 3 1 2 4 F\n"),
        (CON % ("bond", "0 1", "2", ""), "B 1 2 2.0\nB 1 2 F\n"),
        (CON % ("bond", "0 1", "", ""), "B 1 2 F\n"),
    ]
    for con, want in cases:
        d = deck(con)
        ok = want in d and "ModRedundant" in d
        print("%-4s %s" % ("ok" if ok else "FAIL", want))
        if not ok:
            print(d)
        fails += not ok
    # The Calculation Editor unticks 'Use symmetry' for a scan (#507); the
    # key it stores must reach the route card.
    scan = CON % ("torsion", "2 0 1 3", "141.11993", '  <Scan steps="6" step="30.0"/>\n')
    for flag, want in (("0", True), ("1", False)):
        d = deck(scan, "ES.Theory.UseSymmetry: %s\nSymmetry: C2\n" % flag)
        ok = ("NoSymm" in d) == want
        print("%-4s UseSymmetry %s -> NoSymm %s" % ("ok" if ok else "FAIL", flag, want))
        fails += not ok
    # Every scan step prints its MOs (Pop=Always) so each point keeps its
    # orbitals (#549); a plain constraint, or NBO, leaves the default.
    plain = CON % ("torsion", "2 0 1 3", "141.11993", "")
    for con, params, want in ((scan, "", True), (plain, "", False),
                              (scan, "UseNBO: 1\n", False)):
        d = " ".join(deck(con, params).split())
        ok = ("Always" in d) == want and "full" in d
        print("%-4s Pop=Always %s (%s)" % ("ok" if ok else "FAIL", want, params.strip() or "-"))
        fails += not ok
    fails += held()
    return 1 if fails else 0


def held():
    """Gaussian 16 keeps what the deck holds, from a structure that has other values."""
    g16 = next((g for g in (shutil.which("g16"), "/opt/gaussian/g16/g16")
                if g and os.access(g, os.X_OK)), None)
    if g16 is None:
        print("skip Gaussian 16 is not installed: whether values are held is not asked")
        return 0
    fails = 0
    for kind, group, value, name in (("bond", "0 1", "1.60", "R(1,2)"),
                                     ("angle", "2 0 1", "120.0", "A(2,1,3)"),
                                     ("torsion", "2 0 1 3", "40.0", "D(3,1,2,4)")):
        lines = deck(CON % (kind, group, value, "")).split("\n")
        cons = [l for l in lines if re.match(r"[BADX]( \d+)+( |$)", l)]
        work = tempfile.mkdtemp(prefix="ecce-gheld-")
        try:
            root = os.path.dirname(os.path.dirname(g16))
            env = dict(os.environ, GAUSS_SCRDIR=work, GAUSS_EXEDIR=os.path.dirname(g16), g16root=root)
            text = ("%%nprocshared=1\n%%mem=300MB\n#P HF/STO-3G Opt=ModRedundant NoSymm\n\nheld\n\n0 1\n"
                    "O 0.0 0.0 0.0\nO 0.0 0.0 1.40\nH 0.95 0.0 -0.20\nH 0.30 0.90 1.60\n\n%s\n\n"
                    % "\n".join(cons))
            p = subprocess.run([g16], input=text, cwd=work, env=env, capture_output=True, text=True)
        finally:
            shutil.rmtree(work, ignore_errors=True)
        last = p.stdout.rsplit("Optimized Parameters", 1)[-1]
        m = re.search(r"! \S+\s+%s\s+(-?\d+\.?\d*)" % re.escape(name), last)
        # the angle is printed as A(2,1,3) or A(3,1,2)
        if m is None and kind == "angle":
            m = re.search(r"! \S+\s+A\(3,1,2\)\s+(-?\d+\.?\d*)", last)
        ok = m is not None and abs(float(m[1]) - float(value)) < 1e-3
        print("%-4s Gaussian holds %s at %s: %s" % ("ok" if ok else "FAIL", name, value, m and m[1]))
        fails += not ok
    return fails


if __name__ == "__main__":
    sys.exit(main())
