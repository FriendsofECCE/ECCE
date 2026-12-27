#!/usr/bin/env python3
"""qm_meta_gga: r2SCAN, TPSS and TPSSh in ecce-qm (#1570).

    meta_gga_test.py ECCE_QM_EXE [--filter REGEX]

Energies against Psi4 (README.md), the default grid against a converged one,
gradients against central differences of the own energy (restricted,
unrestricted, restricted open shell), an optimisation and frequencies against
Psi4, D3(BJ), and the refusals: what is not done must say so.
"""
import math, os, re, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
os.environ.setdefault("ECCE_BASIS_DIR", os.path.join(HERE, "..", "..", "..", "data", "admin", "basissets"))
TOL_E, TOL_GRID, TOL_G, STEP = 1e-5, 1e-6, 1e-7, 1e-3

MOL = {  # charge, multiplicity, atoms in angstrom
    "water": (0, 1, [("O", 0, 0, 0.1173), ("H", 0, 0.7572, -0.4692), ("H", 0, -0.7572, -0.4692)]),
    "formaldehyde": (0, 1, [("C", 0, 0, -0.5296), ("O", 0, 0, 0.6741), ("H", 0, 0.9354, -1.1164), ("H", 0, -0.9354, -1.1164)]),
    "methyl": (0, 2, [("C", 0, 0, 0), ("H", 0, 1.079, 0), ("H", 0.9344, -0.5395, 0), ("H", -0.9344, -0.5395, 0)]),
}
# Psi4 1.11 (libxc 7.2.2), def2-SVP, exact integrals, 250 x 974 unpruned grid; README.md
PSI4 = {
    ("water", "r2scan"): -76.31731237417571, ("water", "tpss"): -76.36003550469219,
    ("water", "tpssh"): -76.35311401834375, ("formaldehyde", "r2scan"): -114.34729354975076,
    ("methyl", "ur2scan"): -39.780284655502506, ("methyl", "utpssh"): -39.81483644883223,
}
# Water r2SCAN optimised (Psi4, gau_verytight) and its harmonic frequencies, cm-1
PSI4_OPT_ENERGY = -76.317468488
PSI4_FREQ = (1652.485, 3818.183, 3920.159)
# ORCA 6.1.1 D3BJ for the water above, hartree (TPSS, TPSSh, r2SCAN parameters)
ORCA_D3 = {"tpss": -0.000420443, "tpssh": -0.000368583, "r2scan": -0.000084839}

exe = sys.argv[1]
pick = re.compile(sys.argv[sys.argv.index("--filter") + 1]) if "--filter" in sys.argv else re.compile("")
failures = []


def check(ok, text):
    print("  %s  %s" % ("ok  " if ok else "FAIL", text), flush=True)
    if not ok:
        failures.append(text)


def run(work, mol, method, extra="", atoms=None):
    charge, mult, at = MOL[mol]
    inp = os.path.join(work, "job.qm")
    with open(inp, "w") as f:
        f.write("charge %d\nmultiplicity %d\nmethod %s\nbasis def2-SVP\nconv_energy 1e-11\nconv_grad 1e-8\n%s\ngeometry\n"
                % (charge, mult, method, extra))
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
    for (mol, method), ref in PSI4.items():
        if not pick.search("energy_%s_%s" % (mol, method)):
            continue
        rc, out, err = run(work, mol, method)
        e = energy(out)
        check(rc == 0 and abs(e - ref) < TOL_E,
              "%s %s: %.9f, Psi4 %.9f, difference %.1e Eh %s" % (mol, method, e, ref, e - ref, err.strip()[:200]))
    # r2SCAN is the grid-sensitive one: the default grid against a converged one.
    for mol in ("water", "formaldehyde"):
        if not pick.search("grid_%s" % mol):
            continue
        e0 = energy(run(work, mol, "r2scan")[1])
        e1 = energy(run(work, mol, "r2scan", "grid 250 974\ngrid_prune false")[1])
        check(abs(e0 - e1) < TOL_GRID, "%s r2scan: default grid %.9f, 250 x 974 %.9f, difference %.1e Eh" % (mol, e0, e1, e0 - e1))
    for mol, method in (("formaldehyde", "r2scan"), ("water", "tpssh"), ("methyl", "ur2scan"), ("methyl", "utpss"),
                        ("methyl", "rotpssh")):
        if not pick.search("gradient_%s_%s" % (mol, method)):
            continue
        at = [(s, x + 0.03 * math.sin(i + 1), y + 0.03 * math.sin(2 * i + 0.5), z + 0.03 * math.cos(i))
              for i, (s, x, y, z) in enumerate(MOL[mol][2])]
        rc, out, err = run(work, mol, method, "runtype gradient", at)
        if rc != 0:
            check(False, "%s %s gradient: %s" % (mol, method, err.strip()[-200:]))
            continue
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
    if pick.search("optfreq"):
        rc, out, err = run(work, "water", "r2scan", "runtype optfreq")
        e = energy(out)
        check(rc == 0 and re.search(r"^opt_converged yes", out, re.M) and abs(e - PSI4_OPT_ENERGY) < TOL_E,
              "water r2scan optimised: %.8f, Psi4 %.8f, difference %.1e Eh %s" % (e, PSI4_OPT_ENERGY, e - PSI4_OPT_ENERGY, err.strip()[-200:]))
        m = re.search(r"^hessian_step (\S+)", out, re.M)
        check(m is not None and float(m.group(1)) > 0, "frequencies by finite differences: hessian_step %s" % (m and m.group(1)))
        vib = re.search(r"begin vibrations.*?\n(.*?)end vibrations", out, re.S)
        freq = sorted(float(l.split()[1]) for l in vib.group(1).splitlines() if abs(float(l.split()[1])) > 1) if vib else []
        worst = max(abs(a - b) for a, b in zip(freq, PSI4_FREQ)) if len(freq) == 3 else float("inf")
        check(worst < 2.0, "water r2scan frequencies %s, Psi4 %s, largest difference %.2f cm-1" % (freq, PSI4_FREQ, worst))
    if pick.search("d3"):
        for method, ref in ORCA_D3.items():
            rc, out, err = run(work, "water", method, "dispersion d3bj")
            m = re.search(r"^energy_dispersion\s+(\S+)", out, re.M)
            d = float(m.group(1)) if m else float("nan")
            check(rc == 0 and abs(d - ref) < 1e-9, "water %s D3(BJ) %.9f, ORCA %.9f" % (method, d, ref))
    if pick.search("refusals"):
        rc, out, err = run(work, "water", "r2scan", "excited_states 3")
        check(rc != 0 and "response kernel" in out + err, "excited states are refused: %s" % (err or out).strip()[:160])

print("%d failures" % len(failures))
sys.exit(1 if failures else 0)
