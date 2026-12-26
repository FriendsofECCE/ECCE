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
    "PbH3": (0, 2, "Pb 0 0 0\nH 1.0 1.02 1.0\nH -1.0 -1.0 1.03\nH -1.02 1.0 -1.0"),
}
# molecule, method, basis; LANL2DZ has the terms in 1/r and 1/r^2
FAST = [("HI", "hf", "def2-SVP"), ("AuH", "pbe", "def2-SVP"), ("AgCl", "b3lyp", "def2-SVP"), ("HI", "hf", "LANL2DZ"),
        ("HI+", "hf", "def2-SVP"), ("PbH3", "hf", "def2-SVP")]
SADDLE = "I 0 0 2.72\nC 0 0 0.03\nI 0 0 -2.66\nH 1.07 0 0\nH -0.535 0.927 0\nH -0.535 -0.927 0"

bad = []


def check(ok, text):
    print(("ok   " if ok else "FAIL ") + text)
    if not ok:
        bad.append(text)


def run(name, method, basis, runtype, extra="", numeric=False, molecule=None):
    charge, mult, geom = molecule or MOLECULES[name]
    d = tempfile.mkdtemp(dir=TMP)
    inp, out = os.path.join(d, "a.qm"), os.path.join(d, "a.qmout")
    with open(inp, "w") as f:
        f.write("charge %d\nmultiplicity %d\nmethod %s\nbasis %s\nruntype %s\nconv_energy 1e-11\nconv_grad 1e-8\n%sgeometry\n%s\nend\n"
                % (charge, mult, ("u" if mult > 1 else "") + method, basis, runtype, extra, geom))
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
        cases = [(n, m, "def2-SVP") for n in MOLECULES for m in ("hf", "b3lyp", "pbe")] + FAST[3:4]
    for name, method, basis in cases:
        a = run(name, method, basis, "frequency")
        b = run(name, method, basis, "frequency", numeric=True)
        fa, fb = frequencies(a), frequencies(b)
        off = max((abs(x - y) for x, y in zip(fa, fb)), default=1e9)
        check("hessian_note" not in a and len(fa) == len(fb) and off < (0.1 if method == "hf" else 0.5),
              "%s %s %s: analytic and finite-difference frequencies differ by %.3f cm-1" % (name, method, basis, off))

    # Measured: 260.69 J/(mol K) at 298.15 K and 1 bar (CODATA); 1 atm takes 0.11 off.
    out = run("I2", "pbe", "def2-SVP", "optfreq")
    m = re.search(r"^entropy_ts (\S+)", out, re.M)
    s = float(m.group(1)) * 2625499.64 / 298.15 if m else 0
    check(abs(s - 260.58) < 1.0, "entropy of I2: %.2f J/(mol K), measured 260.58" % s)

    out = run("I-CH3-I", "hf", "def2-SVP", "ts", molecule=(-1, 1, SADDLE))
    f = frequencies(out)
    check(sum(x < -50 for x in f) == 1, "I- + CH3I: one imaginary frequency, %s" % f[:1])
    at = [[float(x) for x in r[3:6]] for r in rows(out, "atoms")]
    if at:
        left, right = math.dist(at[0], at[1]), math.dist(at[2], at[1])
        check(abs(left - right) < 0.005 and 2.5 < left < 2.9, "its saddle point is symmetric: C-I %.3f and %.3f angstrom" % (left, right))
        geom = "\n".join("%s %s %s %s" % (r[1], r[3], r[4], r[5]) for r in rows(out, "atoms"))
        out = run("I-CH3-I", "hf", "def2-SVP", "irc", "irc_step 0.3\nirc_max_points 3\n", molecule=(-1, 1, geom))
        e = [float(r[2]) for r in rows(out, "irc_table")]
        check(len(e) == 7 and e[:4] == sorted(e[:4]) and e[3:] == sorted(e[3:], reverse=True), "its reaction path falls on both sides")

    # A diatomic turns without changing its Raman intensity.
    act = []
    for geom in ("H 0 0 0\nI 0 0 1.6124515", "H 0 0 0\nI 0 0.8 1.4"):
        r = rows(run("HI", "hf", "def2-SVP", "frequency", "raman\n", molecule=(0, 1, geom)), "vibrations")
        act.append(float(r[-1][3]) if r and len(r[-1]) > 3 else 0.0)
    check(act[0] > 1 and abs(act[0] - act[1]) < 0.01 * act[0], "Raman activity of HI: %.2f, turned %.2f" % tuple(act))

    print("%d failed" % len(bad))
    return 1 if bad else 0


if __name__ == "__main__":
    EXE, BDIR = os.path.abspath(sys.argv[1]), sys.argv[2]
    with tempfile.TemporaryDirectory(prefix="ecp_freq_") as TMP:
        sys.exit(main())
