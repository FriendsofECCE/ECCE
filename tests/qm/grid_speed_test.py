#!/usr/bin/env python3
"""qm_grid_speed (#1473): the fast paths of the DFT grid change no result.

    grid_speed_test.py ECCE_QM_EXE [--full]

Reference: full grid in every SCF cycle, baseline loops, one thread
(ECCE_QM_FULL_GRID, ECCE_QM_SIMD=base).  Against it the default path and the
baseline loops with the small first grid, both on four threads.  -v must name
the loops and the grids used, so that a path that is not taken fails the test.
C2, O2, TiO and the stretched molecules have more than one SCF
solution within reach.  Open-shell 3d atoms are left to
qm_roks_atoms: their cycles depend on rounding, with or without this code.
"""
import os, re, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from cpu_loops import has_avx2
from molecules import MOLECULES

TOL_E, TOL_G, TOL_F = 1e-8, 1e-6, 0.05  # hartree, hartree/bohr, cm-1

def diatomic(a, b, r): return [(a, 0, 0, 0), (b, 0, 0, r)]

CASES = [  # name, charge, multiplicity, atoms, method, basis, runtype
    ("c2", *MOLECULES["c2"], "b3lyp", "6-31G*", "gradient"),
    ("o2-roks", *MOLECULES["o2"], "rob3lyp", "6-31G*", "energy"),
    ("o2-uks", *MOLECULES["o2"], "ub3lyp", "6-31G*", "frequency"),
    ("lif", *MOLECULES["lif"], "b3lyp", "6-31G*", "gradient"),
    ("ch3oh-svwn", *MOLECULES["ch3oh"], "svwn", "6-31G*", "frequency"),
    ("nh3-pbe0", *MOLECULES["nh3"], "pbe0", "def2-TZVP", "frequency"),
    ("n2-stretched", 0, 1, diatomic("N", "N", 2.2), "b3lyp", "6-31G*", "energy"),
    ("ch2-singlet", 0, 1, [("C", 0, 0, 0), ("H", 0.8627, 0, 0.6985), ("H", -0.8627, 0, 0.6985)], "pbe", "6-31G*", "gradient"),
    ("mgo", 0, 1, diatomic("Mg", "O", 1.75), "pbe", "6-31G*", "energy"),
    ("ch3br", 0, 1, [("C", 0, 0, 0), ("Br", 0, 0, 1.95), ("H", 1.02, 0, -0.35), ("H", -0.51, 0.8833, -0.35), ("H", -0.51, -0.8833, -0.35)],
     "b3lyp", "def2-SVP", "gradient"),
    ("cuf", 0, 1, diatomic("Cu", "F", 1.745), "b3lyp", "6-31G*", "gradient"),
    ("tio", 0, 1, diatomic("Ti", "O", 1.62), "b3lyp", "6-31G*", "energy"),
]
SMALL_GAP = {"ch2-singlet", "mgo"}  # these start again on the full grid
# An open d shell may point anywhere, and the grid is not isotropic: the same
# state, but the energy depends on rounding (seen before #1473 as well).
LOOSE = {"tio": 1e-6}
# A search far off its path: the SCF solution is not a minimum there and the
# CPHF matrix is indefinite.
CLASH = [("Cl", 0.093687, 0, 0.602652), ("C", -0.140923, 0, 2.094447), ("F", 0.009215, 0, 5.042525),
         ("H", 0.421859, 0, 2.818779), ("H", -0.191919, 0.013215, 3.120799), ("H", -0.191919, -0.013215, 3.120799)]
CASES.append(("clash", -1, 1, CLASH, "b3lyp", "6-31G*", "frequency"))
LOOSE_G = {"clash": 1e-5}  # gradients of tens of hartree/bohr; it may start again or not
FULL = [("benzene", *MOLECULES["benzene"], "b3lyp", "6-31G*", "frequency")]

fails = 0

def check(ok, what):
    global fails
    print("  %s %s" % ("ok  " if ok else "FAIL", what))
    fails += not ok

def run(exe, work, case, env, extra=""):
    name, charge, mult, atoms, method, basis, runtype = case
    deck = os.path.join(work, name + ".qm")
    with open(deck, "w") as f:
        f.write("charge %d\nmultiplicity %d\nmethod %s\nbasis %s\nruntype %s\nmaxiter 300\n%sgeometry\n" % (charge, mult, method, basis, runtype, extra))
        for a in atoms:
            f.write("%s %.10f %.10f %.10f\n" % tuple(a))
        f.write("end\n")
    e = {k: v for k, v in os.environ.items() if not k.startswith("ECCE_QM_")}
    e.update(env)
    p = subprocess.run([exe, "-v", deck], capture_output=True, text=True, env=e)
    r = {"rc": p.returncode, "loops": re.findall(r"^grid loops: (\S+)", p.stderr, re.M),
         "again_grad": [float(x) for x in re.findall(r"starting again.*\n.*grad\| = (\S+)", p.stderr)],
         "small": len(re.findall("small grid$", p.stderr, re.M)), "full": len(re.findall("full grid$", p.stderr, re.M)), "fallback": "analytic Hessian unavailable" in p.stderr, "restarts": p.stderr.count("starting again"), "grad": [], "freq": []}
    sect = None
    for line in p.stdout.splitlines():
        t = line.split()
        if not t:
            continue
        if t[0] == "energy_total":
            r["energy"] = float(t[1])
        elif t[0] == "converged":
            r["converged"] = t[1]
        elif t[0] == "begin":
            sect = t[1]
        elif t[0] == "end":
            sect = None
        elif sect == "gradient":
            r["grad"] += [float(x) for x in t[2:5]]
        elif sect == "vibrations":
            r["freq"].append(float(t[1]))
    return r

def worst(a, b):
    return max(abs(x - y) for x, y in zip(a, b)) if a and len(a) == len(b) else float("inf")

def stored_start(exe, work):
    """Orbitals given with read_orbitals are still the start when the small
    grid is given up: Mg-O stretched by 0.15 A from the ones stored."""
    orb = "write_orbitals %s\n", os.path.join(work, "mgo.orb")
    near, far = ("mgo-near", 0, 1, diatomic("Mg", "O", 1.75), "pbe", "6-31G*", "energy"), ("mgo-far", 0, 1, diatomic("Mg", "O", 1.90), "pbe", "6-31G*", "energy")
    run(exe, work, near, {"OMP_NUM_THREADS": "4"}, orb[0] % orb[1])
    atoms = run(exe, work, far, {"OMP_NUM_THREADS": "4"})
    stored = run(exe, work, far, {"OMP_NUM_THREADS": "4"}, "read_orbitals %s\n" % orb[1])
    ga, gs = (atoms["again_grad"] or [0])[0], (stored["again_grad"] or [1e9])[0]
    print("stored start, MgO")
    check(atoms["restarts"] == stored["restarts"] == 1 and gs < 0.2 * ga and stored["full"] < atoms["full"] and
          abs(stored.get("energy", 1e9) - atoms.get("energy", 0)) < TOL_E,
          "first gradient on the full grid %.1e (from atoms %.1e), %d full-grid cycles (%d)" % (gs, ga, stored["full"], atoms["full"]))
    # A converged start with a small gap: the orbitals of a partly filled pi
    # shell turn on the grid, and the small grid never let the SCF end.  A few
    # cycles are lost where it is given up; 200 were not enough before.
    for name, a, b, r, method in (("b2", "B", "B", 1.6, "pbe"), ("o2-singlet", "O", "O", 1.21, "svwn"), ("n2", "N", "N", 1.1, "pbe")):
        case = (name, 0, 1, diatomic(a, b, r), method, "STO-3G", "energy")
        orb = os.path.join(work, name + ".orb")
        first = run(exe, work, case, {"OMP_NUM_THREADS": "1"}, "write_orbitals %s\n" % orb)
        again = run(exe, work, case, {"OMP_NUM_THREADS": "1"}, "read_orbitals %s\n" % orb)
        check(first.get("converged") == again.get("converged") == "yes" and again["small"] + again["full"] <= 25 and
              abs(again["energy"] - first["energy"]) < 1e-7,
              "%s from its own orbitals: %d cycles, converged %s" % (name, again["small"] + again["full"], again.get("converged")))

def main():
    #  The second start (#1476) always uses the full grid; its cycles say nothing here.
    os.environ["ECCE_QM_SECOND_START"] = "off"
    exe = os.path.abspath(sys.argv[1])
    cases = CASES + (FULL if "--full" in sys.argv else [])
    avx2 = has_avx2()
    with tempfile.TemporaryDirectory() as work:
        for case in cases:
            ref = run(exe, work, case, {"OMP_NUM_THREADS": "1", "ECCE_QM_SIMD": "base", "ECCE_QM_FULL_GRID": "1"})
            print("%s %s/%s %s  E %s" % (case[0], case[4], case[5], case[6], ref.get("energy")))
            check(ref["rc"] == 0 and ref.get("converged") == "yes" and ref["loops"] == ["base"] and ref["small"] == 0 and ref["full"] > 0,
                  "reference converged on the full grid with the baseline loops")
            for label, env in (("default", {}), ("baseline loops", {"ECCE_QM_SIMD": "base"})):
                r = run(exe, work, case, dict(env, OMP_NUM_THREADS="4"))
                want = "base" if env or not avx2 else "avx2"
                closed = case[2] == 1 and case[0] not in ("cuf", "tio", "ch3br")  # beyond Ar: always the full grid
                again = r["restarts"] > 0
                path = r["loops"] == [want] and (r["small"] > 0) == closed and 0 < r["full"] and (case[0] == "clash" or again == (case[0] in SMALL_GAP))
                de = abs(r.get("energy", 1e9) - ref.get("energy", 0))
                msg = "%s (%s, %d small + %d full grid cycles, reference %d): dE %.1e" % (label, want, r["small"], r["full"], ref["full"], de)
                ok = r["rc"] == 0 and r.get("converged") == "yes" and path and de < LOOSE.get(case[0], TOL_E)
                if closed and not again:
                    ok = ok and r["full"] < ref["full"]
                if case[6] != "energy":
                    dg = worst(ref["grad"], r["grad"])
                    ok, msg = ok and dg < LOOSE_G.get(case[0], TOL_G), msg + ", dgrad %.1e" % dg
                if case[6] == "frequency":
                    if r["fallback"]:
                        ok, msg = False, msg + ", analytic Hessian given up"
                    df = worst(ref["freq"], r["freq"])
                    ok, msg = ok and df < TOL_F, msg + ", dfreq %.1e cm-1" % df
                check(ok, msg)
        stored_start(exe, work)
    print("%d failures" % fails)
    sys.exit(1 if fails else 0)

main()
