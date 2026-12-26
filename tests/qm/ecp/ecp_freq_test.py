#!/usr/bin/env python3
"""Frequencies, transition states, reaction paths and Raman intensities with
effective core potentials in ecce-qm.

    ecp_freq_test.py ECCE_QM_EXE BASIS_DIR [--all]

The analytic Hessian is compared with ecce-qm's own finite differences of the
gradient, whose potential part ecp_test.py checks against energy differences.
Every molecule lies askew, so that no component is zero by symmetry.
"""
import math, os, re, subprocess, sys, tempfile

# molecule: charge, multiplicity, geometry (angstrom)
MOLECULES = {
    "HI": (0, 1, "H 0.3 0.1 0.2\nI 0.3 0.9 1.6"),
    "I2": (0, 1, "I 0 0 0\nI 1.0 1.2 2.18"),
    "AgCl": (0, 1, "Ag 0 0 0\nCl 0.6 1.0 1.98"),
    "AuH": (0, 1, "Au 0 0 0\nH 0.5 0.7 1.27"),
    "PdCl2": (0, 1, "Pd 0 0 0\nCl 0.5 1.0 1.8\nCl -0.9 -1.5 -1.3"),
    "CH3I": (0, 1, "C 0 0 0\nI 0.1 0.2 2.15\nH 1.03 0 -0.36\nH -0.51 0.9 -0.33\nH -0.5 -0.88 -0.38"),
    "PbH4": (0, 1, "Pb 0 0 0\nH 1.0 1.02 1.0\nH -1.0 -1.0 1.03\nH -1.02 1.0 -1.0\nH 1.0 -1.0 -1.01"),
    "HI+": (1, 2, "H 0.3 0.1 0.2\nI 0.3 0.9 1.6"),
    "HBr": (0, 1, "H 0.3 0.1 0.2\nBr 0.3 0.8 1.4"),
    "PbH3": (0, 2, "Pb 0 0 0\nH 1.0 1.02 1.0\nH -1.0 -1.0 1.03\nH -1.02 1.0 -1.0"),
}
# Density fitting and the solvent have no data beyond krypton, so bromine with
# LANL2DZ's potential stands in.  The set is called def2-SVP to get a fitting set.
BR = """density_fitting true
basis_data
shell H S
13.010701 0.019682158
1.9622572 0.13796524
0.44453796 0.47831935
shell H S
0.12194962 1
shell H P
0.8 1
shell Br S
1.1590 -3.0378769
0.7107 3.3703735
shell Br S
0.1905 1
shell Br P
2.6910 -0.11898
0.4446 1.0424471
shell Br P
0.1377 1
end
ecp
core Br 28
potential local
1 213.6143969 -28
2 41.058538 -134.9268852
2 8.708653 -41.9271913
2 2.6074661 -5.933642
potential s
0 54.1980682 3
1 32.9053558 27.3430642
2 13.674489 118.8028847
2 3.0341152 43.4354876
potential p
0 54.256334 5
1 26.0095593 25.0504252
2 28.2012995 92.6157463
2 9.4341061 95.8249016
2 2.5321764 26.2684983
potential d
0 87.6328721 3
1 61.7373377 22.5533557
2 32.4385104 178.1241988
2 8.7537199 76.9924162
2 1.6633189 9.481827
end
"""
# molecule, method, basis, further input; LANL2DZ has the terms in 1/r and 1/r^2
FAST = [("HI", "hf", "def2-SVP", ""), ("AuH", "pbe", "def2-SVP", ""), ("HI", "hf", "LANL2DZ", ""),
        ("HI+", "b3lyp", "def2-SVP", ""), ("PbH3", "hf", "def2-SVP", ""), ("HBr", "b3lyp", "LANL2DZ", "solvent water\n"),
        ("HBr", "pbe", "def2-SVP", BR), ("HBr", "pbe", "def2-SVP", "solvent water\n" + BR)]
SADDLE = "I 0 0 2.77\nC 0 0 0.01\nI 0 0 -2.75\nH 1.07 0 0\nH -0.535 0.927 0\nH -0.535 -0.927 0"

bad = []


def check(ok, text):
    print(("ok   " if ok else "FAIL ") + text)
    if not ok:
        bad.append(text)


def run(name, method, basis, runtype, extra="", numeric=False, molecule=None):
    charge, mult, geom = molecule or MOLECULES[name]
    d = tempfile.mkdtemp(dir=TMP)
    inp, out = os.path.join(d, "a.qm"), os.path.join(d, "a.qmout")
    tight = "conv_energy 1e-11\nconv_grad 1e-8\n" if runtype == "frequency" else ""
    with open(inp, "w") as f:
        f.write("charge %d\nmultiplicity %d\nmethod %s\nbasis %s\nruntype %s\n%sgeometry\n%s\nend\n"
                % (charge, mult, ("u" if mult > 1 else "") + method, basis, runtype, tight + extra, geom))
    env = dict(os.environ, OMP_NUM_THREADS="2")
    env.pop("ECCE_QM_NUMERIC_HESSIAN", None)
    if numeric:
        env["ECCE_QM_NUMERIC_HESSIAN"] = "1"
    p = subprocess.run([EXE, "--basis-dir", BDIR, "-o", out, inp], capture_output=True, text=True, env=env)
    if p.returncode:
        check(False, "%s %s %s %s stops: %s" % (name, method, basis, runtype, p.stderr[-200:].strip()))
        return ""
    return open(out).read()


def rows(out, name):
    m = re.findall(r"^begin %s\b.*?\n(.*?)^end" % name, out, re.S | re.M)
    return [l.split() for l in m[-1].splitlines()] if m else []


def frequencies(out):
    return [float(r[1]) for r in rows(out, "vibrations")]


def main():
    cases = FAST
    if "--all" in sys.argv:
        cases = [(n, m, "def2-SVP", "") for n in MOLECULES for m in ("hf", "b3lyp", "pbe")] + FAST
    for name, method, basis, extra in cases:
        a = run(name, method, basis, "frequency", extra)
        b = run(name, method, basis, "frequency", extra, numeric=True)
        va, vb = rows(a, "vibrations"), rows(b, "vibrations")
        off = [max((abs(float(x[k]) - float(y[k])) for x, y in zip(va, vb)), default=1e9) for k in (1, 2)]
        what = "".join(w for w, on in ((", solvent", "solvent" in extra), (", density fitting", "density_fitting" in extra)) if on)
        check("hessian_note" not in a and "begin core_potentials" in a and len(va) == len(vb) and
              off[0] < (0.1 if method == "hf" else 0.5) and off[1] < 0.1,
              "%s %s %s%s: analytic and finite-difference frequencies differ by %.3f cm-1, IR intensities by %.4f km/mol"
              % (name, method, basis, what, off[0], off[1]))

    # Measured: 260.69 J/(mol K) at 298.15 K and 1 bar (CODATA); 1 atm takes 0.11 off.
    out = run("I2", "pbe", "def2-SVP", "optfreq")
    m = re.search(r"^entropy_ts (\S+)", out, re.M)
    s = float(m.group(1)) * 2625499.64 / 298.15 if m else 0
    check(abs(s - 260.58) < 1.0, "entropy of I2: %.2f J/(mol K), measured 260.58" % s)

    out = run("I-CH3-I", "hf", "LANL2DZ", "ts", molecule=(-1, 1, SADDLE))
    f = frequencies(out)
    check(sum(x < -50 for x in f) == 1, "I- + CH3I: one imaginary frequency, %.1f cm-1" % min(f, default=0))
    at = [[float(x) for x in r[3:6]] for r in rows(out, "atoms")]
    if at:
        left, right = math.dist(at[0], at[1]), math.dist(at[2], at[1])
        check(abs(left - right) < 0.005 and 2.5 < left < 3.0, "its saddle point is symmetric: C-I %.3f and %.3f angstrom" % (left, right))
        geom = "\n".join("%s %s %s %s" % (r[1], r[3], r[4], r[5]) for r in rows(out, "atoms"))
        out = run("I-CH3-I", "hf", "LANL2DZ", "irc", "irc_step 0.3\nirc_max_points 2\n", molecule=(-1, 1, geom))
        e = [float(r[2]) for r in rows(out, "irc_table")]
        check(len(e) == 5 and e[:3] == sorted(e[:3]) and e[2:] == sorted(e[2:], reverse=True), "its reaction path falls on both sides")

    # A diatomic turns without changing its Raman intensity.
    act = []
    for geom in ("H 0 0 0\nI 0 0 1.6124515", "H 0 0 0\nI 0 0.8 1.4"):
        r = rows(run("HI", "hf", "def2-SVP", "frequency", "raman true\n", molecule=(0, 1, geom)), "raman")
        act.append(float(r[-1][1]) if r else 0.0)
    check(act[0] > 1 and abs(act[0] - act[1]) < 0.01 * act[0], "Raman activity of HI: %.2f, turned %.2f" % tuple(act))

    print("%d failed" % len(bad))
    return 1 if bad else 0


if __name__ == "__main__":
    EXE, BDIR = os.path.abspath(sys.argv[1]), sys.argv[2]
    with tempfile.TemporaryDirectory(prefix="ecp_freq_") as TMP:
        sys.exit(main())
