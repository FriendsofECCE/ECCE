#!/usr/bin/env python3
"""qm_xc_parts: the functional's exchange and correlation apart, and the exact
exchange of the final orbitals (#1570).

    xc_parts_test.py ECCE_QM_EXE [--filter REGEX]

energy_x_dft, energy_c_dft and energy_exchange_exact against Psi4 (README.md)
for water and methyl on the same grid; the H atom against what is exact for
one electron (E_x = -J, E = -0.5 Eh for HF near the basis-set limit); and the
parts adding up to energy_xc for every functional that has a split.
"""
import os, re, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
os.environ.setdefault("ECCE_BASIS_DIR", os.path.join(HERE, "..", "..", "..", "data", "admin", "basissets"))
TOL_PSI4, TOL_SUM = 1e-6, 1e-7
GRID = "grid 250 974\ngrid_prune false"

MOL = {  # charge, multiplicity, atoms in angstrom
    "water": (0, 1, [("O", 0, 0, 0.1173), ("H", 0, 0.7572, -0.4692), ("H", 0, -0.7572, -0.4692)]),
    "methyl": (0, 2, [("C", 0, 0, 0), ("H", 0, 1.079, 0), ("H", 0.9344, -0.5395, 0), ("H", -0.9344, -0.5395, 0)]),
    "h": (0, 2, [("H", 0, 0, 0)]),
}
# Psi4 1.11 (libxc 7.2.2), exact integrals, 250 x 974 unpruned grid; README.md.
# (molecule, basis, method): (exchange part, correlation part, exact exchange)
PSI4 = {
    ("water", "def2-SVP", "pbe"): (-8.93728651308029, -0.330989964660561, -8.952705605858071),
    ("water", "def2-SVP", "pbe0"): (-6.704206548000048, -0.33150048902522666, -8.957584144753257),
    ("water", "def2-SVP", "tpss"): (-9.028578409365224, -0.3331672366802527, -8.958782193739811),
    ("water", "def2-SVP", "hf"): (None, None, -8.958730629173179),
    ("methyl", "def2-SVP", "upbe0"): (-4.618140426489779, -0.2636436235469945, -6.212107004155284),
    ("h", "aug-cc-pV5Z", "upbe"): (-0.30175556107931023, -0.005707557210932223, -0.30682592219615984),
    ("h", "aug-cc-pV5Z", "upbe0"): (-0.22730319738187926, -0.005798493985767065, -0.308651675154335),
    ("h", "aug-cc-pV5Z", "usvwn"): (-0.25641391434357136, -0.021657942082904627, -0.29837920726144473),
}

exe = sys.argv[1]
pick = re.compile(sys.argv[sys.argv.index("--filter") + 1]) if "--filter" in sys.argv else re.compile("")
failures = []


def check(ok, text):
    print("  %s  %s" % ("ok  " if ok else "FAIL", text), flush=True)
    if not ok:
        failures.append(text)


def run(work, mol, basis, method, extra=GRID):
    charge, mult, at = MOL[mol]
    inp = os.path.join(work, "job.qm")
    with open(inp, "w") as f:
        f.write("charge %d\nmultiplicity %d\nmethod %s\nbasis %s\nconv_energy 1e-11\nconv_grad 1e-8\n%s\ngeometry\n"
                % (charge, mult, method, basis, extra))
        for a in at:
            f.write("%s %.12f %.12f %.12f\n" % a)
        f.write("end\n")
    p = subprocess.run([exe, inp], capture_output=True, text=True)
    v = {k: float(x) for k, x in re.findall(r"^(energy_\w+)\s+(\S+)", p.stdout, re.M)}
    if p.returncode != 0:
        check(False, "%s %s %s: rc %d %s" % (mol, basis, method, p.returncode, p.stderr.strip()[-200:]))
    return v


def get(v, k):
    return v.get(k, float("nan"))


with tempfile.TemporaryDirectory() as work:
    for (mol, basis, method), (x, c, k) in PSI4.items():
        if not pick.search("psi4_%s_%s" % (mol, method)):
            continue
        v = run(work, mol, basis, method)
        label = "%s %s %s" % (mol, basis, method)
        for name, ref in (("energy_x_dft", x), ("energy_c_dft", c), ("energy_exchange_exact", k)):
            if ref is None:
                check(name not in v, "%s: no %s" % (label, name))
                continue
            e = get(v, name)
            check(abs(e - ref) < TOL_PSI4, "%s %s %.9f, Psi4 %.9f, difference %.1e Eh" % (label, name, e, ref, e - ref))
    # One electron: no self-exchange beyond -J, no correlation; HF near the
    # basis-set limit gives -0.5 Eh.
    if pick.search("h_atom"):
        v = run(work, "h", "aug-cc-pV5Z", "uhf")
        check(abs(get(v, "energy_total") + 0.5) < 1e-5, "H atom UHF/aug-cc-pV5Z %.8f, exact -0.5" % get(v, "energy_total"))
        for m in ("uhf", "upbe", "upbe0", "usvwn"):
            v = v if m == "uhf" else run(work, "h", "aug-cc-pV5Z", m)
            j, kx = get(v, "energy_coulomb"), get(v, "energy_exchange_exact")
            check(abs(kx + j) < 1e-8, "H atom %s: exact exchange %.9f = -J %.9f" % (m, kx, -j))
    # The parts add up to energy_xc; wB97X has none (libxc evaluates it whole).
    for method, mol in (("b3lyp", "water"), ("cam-b3lyp", "water"), ("lc-wpbe", "water"), ("tpssh", "water"),
                        ("r2scan", "water"), ("svwn", "water"), ("ropbe0", "methyl"), ("utpssh", "methyl")):
        if not pick.search("sum_%s_%s" % (mol, method)):
            continue
        v = run(work, mol, "def2-SVP", method, "")
        s = get(v, "energy_x_dft") + get(v, "energy_c_dft")
        check(abs(s - get(v, "energy_xc")) < TOL_SUM and "energy_exchange_exact" in v,
              "%s %s: x %.9f + c %.9f = %.9f, energy_xc %.9f" % (mol, method, get(v, "energy_x_dft"), get(v, "energy_c_dft"),
                                                             s, get(v, "energy_xc")))
    if pick.search("sum_wb97x"):
        v = run(work, "water", "def2-SVP", "wb97x", "")
        check("energy_x_dft" not in v and "energy_c_dft" not in v and "energy_exchange_exact" in v,
              "water wb97x: no split printed, exact exchange %.9f" % get(v, "energy_exchange_exact"))
    # A global hybrid's exchange is the exact exchange at its weight.
    if pick.search("hybrid_weight"):
        v = run(work, "water", "def2-SVP", "pbe0", "")
        check(abs(0.25 * get(v, "energy_exchange_exact") - get(v, "energy_exchange_hf")) < 1e-10,
              "water pbe0: energy_exchange_hf %.9f = 0.25 x exact %.9f" % (get(v, "energy_exchange_hf"), get(v, "energy_exchange_exact")))
    # Fitted exchange where the SCF fits: within the fitting error of the exact one.
    if pick.search("fitted"):
        a = run(work, "water", "def2-SVP", "pbe", "")
        b = run(work, "water", "def2-SVP", "pbe", "density_fitting true")
        d = get(b, "energy_exchange_exact") - get(a, "energy_exchange_exact")
        check(abs(d) < 1e-3, "water pbe: fitted exact exchange %.9f, exact integrals %.9f, difference %.1e"
              % (get(b, "energy_exchange_exact"), get(a, "energy_exchange_exact"), d))

print("%d failures" % len(failures))
sys.exit(1 if failures else 0)
