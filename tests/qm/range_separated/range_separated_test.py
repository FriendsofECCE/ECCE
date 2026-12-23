#!/usr/bin/env python3
"""qm_range_separated: CAM-B3LYP, wB97X and LC-wPBE in ecce-qm (#563).

    range_separated_test.py ECCE_QM_EXE [--filter REGEX]

Energies against ORCA (README.md), gradients against central differences of
the own energy, frequencies by finite differences, and the refusals: what is
not done must say so, never give a number.
"""
import math, os, re, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
os.environ.setdefault("ECCE_BASIS_DIR", os.path.join(HERE, "..", "..", "..", "data", "admin", "basissets"))
TOL_E, TOL_G, STEP = 1e-5, 1e-7, 1e-3

MOL = {  # charge, multiplicity, method prefix, atoms in angstrom
    "water": (0, 1, "", [("O", 0, 0, 0.1173), ("H", 0, 0.7572, -0.4692), ("H", 0, -0.7572, -0.4692)]),
    "formaldehyde": (0, 1, "", [("C", 0, 0, -0.5296), ("O", 0, 0, 0.6741), ("H", 0, 0.9354, -1.1164), ("H", 0, -0.9354, -1.1164)]),
    "hydroxide": (-1, 1, "", [("O", 0, 0, 0), ("H", 0, 0, 0.97)]),
    "methyl": (0, 2, "u", [("C", 0, 0, 0), ("H", 0, 1.079, 0), ("H", 0.9344, -0.5395, 0), ("H", -0.9344, -0.5395, 0)]),
}
# ORCA 6.1.1, def2-SVP, NORI, DefGrid3, VeryTightSCF; inputs in README.md
ORCA = {
    ("water", "cam-b3lyp"): -76.329758123577, ("water", "wb97x"): -76.337690212621, ("water", "lc-wpbe"): -76.312051867339,
    ("formaldehyde", "cam-b3lyp"): -114.364221240040, ("formaldehyde", "wb97x"): -114.381176618050,
    ("formaldehyde", "lc-wpbe"): -114.330678608822,
    ("hydroxide", "cam-b3lyp"): -75.634884733170, ("hydroxide", "wb97x"): -75.641125251519, ("hydroxide", "lc-wpbe"): -75.614453018115,
    ("methyl", "cam-b3lyp"): -39.777901198010, ("methyl", "wb97x"): -39.790915555697, ("methyl", "lc-wpbe"): -39.781015086842,
}

exe = sys.argv[1]
pick = re.compile(sys.argv[sys.argv.index("--filter") + 1]) if "--filter" in sys.argv else re.compile("")
failures = []

def check(ok, text):
    print("  %s  %s" % ("ok  " if ok else "FAIL", text), flush=True)
    if not ok:
        failures.append(text)

def run(work, mol, method, extra="", atoms=None, prefix=None):
    charge, mult, pre, at = MOL[mol]
    inp = os.path.join(work, "job.qm")
    with open(inp, "w") as f:
        f.write("charge %d\nmultiplicity %d\nmethod %s%s\nbasis def2-SVP\nconv_energy 1e-11\nconv_grad 1e-8\n%s\ngeometry\n"
                % (charge, mult, pre if prefix is None else prefix, method, extra))
        for a in atoms or at:
            f.write("%s %.12f %.12f %.12f\n" % a)
        f.write("end\n")
    p = subprocess.run([exe, inp], capture_output=True, text=True)
    return p.returncode, p.stdout, p.stderr

def energy(out):
    m = re.search(r"^energy_total\s+(\S+)", out, re.M) or re.search(r"^energy\s+(\S+)", out, re.M)
    return float(m.group(1)) if m else float("nan")

def gradient(out, n):
    lines = out.splitlines()
    k = next(i for i, l in enumerate(lines) if re.match(r"(begin )?gradient\b", l))
    g = []
    for l in lines[k + 1:]:
        v = re.findall(r"-?\d+\.\d+(?:[eE][-+]?\d+)?", l)
        if len(v) >= 3:
            g += [float(x) for x in v[-3:]]
        if len(g) == 3 * n:
            return g
    raise SystemExit("no gradient in the output")

with tempfile.TemporaryDirectory() as work:
    for (mol, method), ref in ORCA.items():
        if not pick.search("energy_%s_%s" % (mol, method)):
            continue
        rc, out, err = run(work, mol, method)
        e = energy(out)
        check(rc == 0 and abs(e - ref) < TOL_E, "%s %s: %.8f, ORCA %.8f, difference %.1e Eh %s" % (mol, method, e, ref, e - ref, err.strip()[:200]))
    for method in ("cam-b3lyp", "wb97x", "lc-wpbe"):
        for mol in ("formaldehyde", "methyl"):
            if not pick.search("gradient_%s_%s" % (mol, method)):
                continue
            at = [(s, x + 0.03 * math.sin(i + 1), y + 0.03 * math.sin(2 * i + 0.5), z + 0.03 * math.cos(i))
                  for i, (s, x, y, z) in enumerate(MOL[mol][3])]
            rc, out, err = run(work, mol, method, "runtype gradient", at)
            g = gradient(out, len(at))
            worst = 0
            for i, c in ((0, 2), (1, 1), (2, 0)):
                e = []
                for k in (-2, -1, 1, 2):
                    b = [list(a) for a in at]
                    b[i][1 + c] += k * STEP * 0.529177210903
                    e.append(energy(run(work, mol, method, "", [tuple(a) for a in b])[1]))
                num = (e[0] - 8 * e[1] + 8 * e[2] - e[3]) / (12 * STEP)
                worst = max(worst, abs(num - g[3 * i + c]))
            check(worst < TOL_G, "%s %s gradient: largest difference from the energy's %.1e Eh/bohr" % (mol, method, worst))
            net = max(abs(sum(g[c::3])) for c in range(3))
            check(net < 1e-8, "%s %s gradient: net force %.1e" % (mol, method, net))
    if pick.search("refusals"):
        for extra, word in (("density_fitting yes", "density_fitting"), ("excited_states 3", "excited_states"),
                            ("dispersion d3bj", "no parameters")):
            rc, out, err = run(work, "water", "cam-b3lyp", extra)
            check(rc != 0 and word in out + err, "%s is refused: %s" % (extra, (err or out).strip()[:160]))
    if pick.search("frequencies"):
        at = MOL["water"][3]
        rc, out, err = run(work, "water", "lc-wpbe", "runtype frequency\ngrid 50 194")
        m = re.search(r"^hessian_step (\S+)", out, re.M)
        check(rc == 0 and m is not None and float(m.group(1)) > 0,
              "frequencies by finite differences: hessian_step %s %s" % (m and m.group(1), err.strip()[-200:]))

print("%d failures" % len(failures))
sys.exit(1 if failures else 0)
