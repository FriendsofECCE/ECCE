#!/usr/bin/env python3
"""qm_second_start (#1476): an SCF that ends with a small gap is started again
with the occupied and the empty orbital turned by 45 degrees, and the lower
solution is kept.

    second_start_test.py ECCE_QM_EXE

* Twisted ethylene and square cyclobutadiene, turned and shifted at random:
  every start reaches the lower energy, exact and fitted.
* Open shells (UHF, UKS, ROHF, ROKS) with a solution the usual start misses.
* A closed shell stays closed; an unrestricted singlet is not polarised.
* Ordinary molecules get no second start and the same number of cycles.
* read_orbitals keeps the state of the orbitals.
* A broken-symmetry solution of a linear molecule (PdCl2) is kept although
  its gradient stays on a floor.
* Optimisation, scan, IRC and finite differences: one second start, at the first
  geometry, and no jump along the path.
"""
import concurrent.futures as cf, itertools, json, math, os, random, re, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from molecules import MOLECULES

fails = 0
number = itertools.count()


def check(ok, what):
    global fails
    print("  %s %s" % ("ok  " if ok else "FAIL", what), flush=True)
    fails += not ok


def run(exe, work, atoms, method, basis, extra="", charge=0, mult=1, off=False, always=False):
    deck = os.path.join(work, "%d.qm" % next(number))
    with open(deck, "w") as f:
        f.write("charge %d\nmultiplicity %d\nmethod %s\nbasis %s\nlocalise false\nmaxiter 200\n%sgeometry\n" % (charge, mult, method, basis, extra))
        f.write("".join("%s %.10f %.10f %.10f\n" % tuple(a) for a in atoms) + "end\n")
    env = dict(os.environ, OMP_NUM_THREADS="1")
    env.pop("ECCE_QM_SECOND_START", None)
    if off or always:
        env["ECCE_QM_SECOND_START"] = "off" if off else "all"
    p = subprocess.run([exe, "-v", deck], capture_output=True, text=True, env=env)
    find = lambda pat: (re.search(pat, p.stdout, re.M) or [None, None])[1]
    e = find(r"^energy_total\s+(\S+)")
    return dict(e=float(e) if e and "\nconverged yes" in p.stdout else float("nan"), rc=p.returncode, starts=len(re.findall("^second start, ", p.stderr, re.M)),
                note=find(r"^second_start (.*)"), it=int(find(r"^iterations (\d+)") or 0), log="ecce-qm: note: second SCF start" in p.stderr,
                reference=find(r"^reference (\S+)"), s2=float(find(r"^s_squared\s+(\S+)") or "nan"), out=p.stdout, err=p.stderr)


def moved(atoms, r):
    q = [r.gauss(0, 1) for _ in range(4)]
    s = math.sqrt(sum(x * x for x in q))
    w, x, y, z = (v / s for v in q)
    R = ((1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)), (2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)),
         (2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)))
    t = [r.uniform(-2, 2) for _ in range(3)]
    return [(a[0],) + tuple(sum(R[i][k] * a[1 + k] for k in range(3)) + t[i] for i in range(3)) for a in atoms]


def pair(a, b, d):
    return [(a, 0, 0, 0), (b, 0, 0, d)]


def main():
    exe = os.path.abspath(sys.argv[1])
    ethylene = [("C", 0, 0, .665), ("C", 0, 0, -.665), ("H", .923, 0, 1.23), ("H", -.923, 0, 1.23), ("H", 0, .923, -1.23), ("H", 0, -.923, -1.23)]
    cbd = [("C", .69 * x, .69 * y, 0) for x, y in ((1, 1), (-1, 1), (-1, -1), (1, -1))] + [("H", 1.45 * x, 1.45 * y, 0) for x, y in ((1, 1), (-1, 1), (-1, -1), (1, -1))]
    with tempfile.TemporaryDirectory() as work, cf.ThreadPoolExecutor(4) as ex:
        print("the lower solution from every orientation")
        r = random.Random(1476)
        # hartree; the higher solution is 0.0335 and 0.0267 above
        for name, atoms, basis, exact, fitted in (("ethylene, twisted", ethylene, "6-31G*", -77.851968, -77.851962), ("cyclobutadiene", cbd, "STO-3G", -151.665005, -151.665474)):
            for fit, want in ((False, exact), (True, fitted)):
                got = list(ex.map(lambda a: run(exe, work, a, "hf", basis, "density_fitting true\n" if fit else ""), [moved(atoms, r) for _ in range(40)]))
                e = [g["e"] for g in got]
                check(max(e) - min(e) < 1e-6 and abs(e[0] - want) < 5e-6, "%s %s: 40 orientations %.6f to %.6f" % (name, "fitted" if fit else "exact", min(e), max(e)))
                check(all(g["starts"] and g["note"] and g["reference"] == "rhf" for g in got), "  each with a second start, closed shell; it changed %d" % sum(g["log"] for g in got))

        print("solutions the usual start misses")
        c2, b2 = pair("C", "C", 1.2425), pair("B", "B", 1.6)
        for name, atoms, q, m, method, basis, low in (("C2", c2, 0, 1, "hf", "6-31G*", .028), ("C2+", pair("C", "C", 1.3), 1, 2, "uhf", "6-31G*", .11), ("C2+", pair("C", "C", 1.3), 1, 2, "ub3lyp", "6-31G*", .029),
                                                      ("B2 triplet", b2, 0, 3, "rohf", "STO-3G", .02)):
            a, b = run(exe, work, atoms, method, basis, "", q, m, True), run(exe, work, atoms, method, basis, "", q, m)
            check(a["e"] - b["e"] > low and b["log"] and " lower was found and kept" in (b["note"] or "") and a["note"] is None, "%s %s: %.6f, without %.6f; %s" % (name, method, b["e"], a["e"], b["note"]))
            last = re.findall(r"^progress scf cycle=(\d+) energy=(\S+)(.*)", b["out"], re.M)[-1]
            check(abs(float(last[1]) - b["e"]) < 1e-9 and "converged=yes" in last[2] and int(last[0]) == b["it"], "  the last progress line is the kept solution's")
        u = run(exe, work, pair("H", "H", 2.5), "uhf", "6-31G*")
        c = run(exe, work, pair("H", "H", 2.5), "hf", "6-31G*")
        check(abs(u["e"] - c["e"]) < 1e-6 and u["starts"] > 0 and abs(u["s2"]) < 1e-6, "unrestricted H2 at 2.5 A keeps the closed-shell energy without guess_mix")

        print("ordinary molecules")
        for name in ("h2o", "nh3", "ch4", "co", "n2", "benzene", "ch3oh", "hcl", "nh3+", "o2"):
            q, m, atoms = MOLECULES[name]
            for method in ("hf", "b3lyp", "pbe"):
                method = ("u" if m > 1 else "") + method
                a, b = run(exe, work, atoms, method, "6-31G*", "", q, m, True), run(exe, work, atoms, method, "6-31G*", "", q, m)
                if not (b["starts"] == 0 and b["note"] is None and (a["e"], a["it"]) == (b["e"], b["it"])):
                    check(False, "%s %s: %d second starts, %s cycles instead of %s" % (name, method, b["starts"], b["it"], a["it"]))
        check(True, "compared")

        print("given orbitals keep their state")
        orb = os.path.join(work, "high.orb")
        high = run(exe, work, c2, "hf", "6-31G*", "write_orbitals %s\n" % orb, off=True)
        again = run(exe, work, c2, "hf", "6-31G*", "read_orbitals %s\n" % orb)
        check(abs(high["e"] - again["e"]) < 1e-7 and again["starts"] == 0 and "given orbitals" in (again["note"] or ""), "C2: %.6f from its orbitals, %s" % (again["e"], again["note"]))

        print("paths")
        ts = json.load(open(os.path.join(HERE, "irc_oracle.json")))
        ts = next(iter(ts.values()))["ts_xyz"]
        for name, atoms, extra in (("C2 optimisation", c2, "runtype optimize\n"), ("C2 scan", c2, "runtype optimize\nscan\nbond 1 2 1.20 1.50 7\nend\n"),
                                   ("C2 finite differences", c2, "runtype frequency\nnumeric_hessian true\nparallel_points false\n"),
                                   ("HCN reaction path", ts, "runtype irc\nirc_step 0.1\nirc_max_points 4\n")):
            irc = "irc" in extra  # its gap is wide: started again on request
            p = run(exe, work, atoms, "hf", "6-31G*", extra, always=irc)
            first = p["err"].find("second start, ")
            later = p["err"].rfind("second start, ")
            # Every SCF after the first begins again at "iter 1"; none may come between or before the starts.
            scfs = p["err"][:later].count("\niter 1 ")
            check(p["rc"] == 0 and first > 0 and scfs == p["starts"] + 1 and ("no lower" if irc else "lower was found") in (p["note"] or ""), "%s: %d second starts, all at the first geometry; %s" % (name, p["starts"], p["note"]))
            if "scan" in name:
                table = re.findall(r"^begin scan_table.*?\n(.*?)^end scan_table", p["out"], re.S | re.M)[-1]
                e = [float(l.split()[2]) for l in table.splitlines()]
                bend = [e[i + 3] - 3 * e[i + 2] + 3 * e[i + 1] - e[i] for i in range(len(e) - 3)]
                # the other solution is 0.015 to 0.09 away
                check(len(e) == 7 and max(abs(x) for x in bend) < 3e-3, "  smooth: third differences up to %.1e Eh" % max(abs(x) for x in bend))

        print("a lower solution that turns about the molecular axis")
        # PdCl2 B3LYP (#1546): the broken-symmetry solution 6.0 mEh below the
        # symmetric one leaves the gradient on a floor near 7e-7 (the grid alone
        # fixes its orientation); it must still count as converged and be kept.
        pd = run(exe, work, [("Pd", 0, 0, 0), ("Cl", 0, 0, 2.17), ("Cl", 0, 0, -2.17)], "b3lyp", "def2-SVP")
        check(abs(pd["e"] - -1047.856925) < 5e-5 and "lower was found" in (pd["note"] or ""),
              "PdCl2 B3LYP/def2-SVP: %.6f (the symmetric solution is -1047.850901); %s" % (pd["e"], pd["note"]))
    print("%d failures" % fails)
    return 1 if fails else 0


sys.exit(main())
