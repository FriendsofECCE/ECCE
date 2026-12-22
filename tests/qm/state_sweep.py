#!/usr/bin/env python3
"""qm_state_sweep (#1473): the short cuts of the SCF find the state the plain
one finds, and end whenever it ends.

    state_sweep.py ECCE_QM_EXE [--jobs N] [--fit]

Closed-shell molecules and geometries, many with a small gap, near a crossing
or stretched, TiO and ZnO, with Hartree-Fock, four functionals and two basis
sets, on one thread.  The reference uses the full grid in every cycle; the default
path must converge wherever it does, to the same energy within 1e-6 Eh (a
partly filled degenerate shell may turn on the grid), from three starts:
  atoms    the usual start;
  stored   the reference's own converged orbitals (read_orbitals);
  moved    the same orbitals, every atom moved by up to 0.04 A.
Then relaxed scans and optimisations of small-gap molecules, where every step
starts from the last one's orbitals.
--fit (#1472): density fitting from atoms and from the reference's orbitals must
give one energy.  Its distance from the exact one depends on the basis and the
elements (1.8 mEh per atom for Br in STO-3G) and says nothing about the state.
"""
import concurrent.futures as cf, math, os, random, re, subprocess, sys, tempfile

def d(a,b,r): return [(a,0,0,0),(b,0,0,r)]
def w(r,ang=104.5): t=math.radians(ang/2); return [("O",0,0,0),("H",r*math.sin(t),0,r*math.cos(t)),("H",-r*math.sin(t),0,r*math.cos(t))]
def tri(a,b,c,r,ang): t=math.radians(ang/2); return [(b,0,0,0),(a,r*math.sin(t),0,r*math.cos(t)),(c,-r*math.sin(t),0,r*math.cos(t))]
def eth(tw):
    m=[("C",0,0,0.665),("C",0,0,-0.665)]
    for z,p in ((1.23,0),(-1.23,tw)):
        for s in (1,-1): m.append(("H",s*0.923*math.cos(math.radians(p)),s*0.923*math.sin(math.radians(p)),z))
    return m
cbd=[("C",.69,.69,0),("C",-.69,.69,0),("C",-.69,-.69,0),("C",.69,-.69,0)]+[("H",x,y,0) for x,y in ((1.45,1.45),(-1.45,1.45),(-1.45,-1.45),(1.45,-1.45))]
M={}
for r in (1.15,1.2425,1.3,1.4,1.55,1.7): M["C2_%.2f"%r]=d("C","C",r)
for r in (1.1,1.5,1.8,2.2): M["N2_%.1f"%r]=d("N","N",r)
for r in (1.41,1.8): M["F2_%.1f"%r]=d("F","F",r)
for r in (.96,1.5,2.2): M["H2O_%.1f"%r]=w(r)
for a in (0,45,80,90): M["C2H4_%d"%a]=eth(a)
M.update(BN=d("B","N",1.28),BeO=d("Be","O",1.33),MgO=d("Mg","O",1.75),B2=d("B","B",1.6),Si2=d("Si","Si",2.25),O2s=d("O","O",1.21),CO=d("C","O",1.13),SiO=d("Si","O",1.51),
 NaCl=d("Na","Cl",2.36),LiH30=d("Li","H",3.0),O3=tri("O","O","O",1.27,117),CH2=tri("H","C","H",1.11,102),SO2=tri("O","S","O",1.45,119),CBD=cbd,H2_25=d("H","H",2.5),S2=d("S","S",1.9),P2=d("P","P",1.9),GeO=d("Ge","O",1.62),Se2=d("Se","Se",2.17),Br2=d("Br","Br",2.3))
M["TiO"] = d("Ti", "O", 1.62)
M["ZnO"] = d("Zn", "O", 1.72)
SAME = 1e-6  # hartree
FULL = {"ECCE_QM_FULL_GRID": "1"}
# Two SCF solutions within reach of the usual start, and rounding or the small
# fitting error decides.  With exact integrals the choice also changes when the
# atoms move by 1e-5 A (C2H4, ZnO), passes through the other solution (H2) or
# misses the lower one (H2O).  In C2H4_90/6-31G* and CBD, with a degenerate
# pair at the frontier, it is the exact run that ends 30 mEh too high: moved by
# 1e-7 A it finds the fitted run's state in 38 and 39 of 40 tries.  Only these
# may differ with --fit.
TWO_STATES = {("H2O_2.2", "hf", "STO-3G"), ("C2H4_90", "hf", "STO-3G"), ("C2H4_90", "hf", "6-31G*"), ("CBD", "hf", "STO-3G"),
              ("H2_25", "hf", "6-31G*"), ("ZnO", "pbe0", "STO-3G")}
bad = 0


def fail(text):
    global bad
    bad += 1
    print("FAIL " + text, flush=True)


def run(exe, work, name, method, basis, kind, env, extra="", moved=False, runtype="energy"):
    path = os.path.join(work, "_".join((name, method, basis.replace("*", "s"), kind)) + ".qm")
    r = random.Random(name)
    atoms = [(a[0],) + tuple(x + (r.uniform(-0.04, 0.04) if moved else 0.0) for x in a[1:]) for a in M[name]]
    with open(path, "w") as f:
        f.write("method %s\nbasis %s\nmaxiter 200\nlocalise false\nruntype %s\n%sgeometry\n" % (method, basis, runtype, extra))
        f.write("".join("%s %.8f %.8f %.8f\n" % a for a in atoms) + "end\n")
    p = subprocess.run([exe, "-v", path], capture_output=True, text=True, env=dict(os.environ, OMP_NUM_THREADS="1", **env))
    e, c = re.search(r"^energy_total\s+(\S+)", p.stdout, re.M), re.search(r"^converged\s+(\S+)", p.stdout, re.M)
    table = re.findall(r"^begin scan_table.*?\n(.*?)^end scan_table", p.stdout, re.S | re.M)
    return dict(e=float(e[1]) if e else None, ok=bool(c and c[1] == "yes"), rc=p.returncode, fit="\ndensity_fitting " in p.stdout,
                small=len(re.findall("small grid$", p.stderr, re.M)), again=p.stderr.count("starting again"), err=p.stderr,
                steps=[float(x) for x in re.findall(r"^energy_step\s+(\S+)", p.stdout, re.M)],
                scan=[l.split() for l in table[-1].splitlines()] if table else [])


def main():
    exe = os.path.abspath(sys.argv[1])
    jobs = int(sys.argv[sys.argv.index("--jobs") + 1]) if "--jobs" in sys.argv else 4
    fit = "--fit" in sys.argv
    cases = [(n, m, b) for n in M for m in ("svwn", "pbe", "b3lyp", "pbe0", "hf") for b in ("STO-3G", "6-31G*")]
    count = {k: 0 for k in ("atoms", "stored", "moved", "fit")}
    missing = small = again = 0
    with tempfile.TemporaryDirectory() as work, cf.ThreadPoolExecutor(jobs) as ex:
        def job(c):
            orb = os.path.join(work, "_".join(c).replace("*", "s") + ".orb")
            read, f = "read_orbitals %s\n" % orb, "density_fitting true\n"
            res = {"atoms": (run(exe, work, *c, "ref", FULL, "write_orbitals %s\n" % orb), run(exe, work, *c, "quick", {}))}
            if res["atoms"][0]["ok"]:
                if c[1] != "hf":  # Hartree-Fock has no grid
                    res["stored"] = run(exe, work, *c, "sref", FULL, read), run(exe, work, *c, "squick", {}, read)
                    res["moved"] = run(exe, work, *c, "mref", FULL, read, True), run(exe, work, *c, "mquick", {}, read, True)
                if fit:
                    res["fit"] = run(exe, work, *c, "fitref", FULL, f + read), run(exe, work, *c, "fit", {}, f)
            return c, res
        for c, res in ex.map(job, cases):
            if res["atoms"][0]["e"] is None:
                missing += 1
                if "has no functions for element" not in res["atoms"][0]["err"]:
                    fail("%s: no energy: %s" % (c, res["atoms"][0]["err"][-200:]))
                continue
            for kind, (ref, quick) in res.items():
                small += quick["small"] > 0
                again += quick["again"] > 0
                if "not used" in ref["err"] + quick["err"]:
                    fail("%s %s: the stored orbitals were not read" % (c, kind))
                if kind == "fit" and not (ref["fit"] and quick["fit"]):
                    fail("%s: ran without fitting" % (c,))
                if not ref["ok"]:
                    if quick["ok"]:
                        print("note %s %s: converges, the reference does not" % (c, kind))
                    continue
                count[kind] += 1
                de = abs((quick["e"] or 1e9) - ref["e"])
                if kind == "fit" and c in TWO_STATES and quick["ok"]:
                    print("note %s: fitted from atoms %.6f, from the exact orbitals %.6f" % (c, quick["e"], ref["e"]))
                    continue
                if not quick["ok"] or de > SAME:
                    fail("%s %s: %s, dE %.2e (reference %.6f)" % (c, kind, "converged" if quick["ok"] else "not converged", de, ref["e"]))
        paths = 0
        for name, method, runtype, extra in (("CH2", "pbe", "optimize", ""), ("CH2", "b3lyp", "optimize", ""), ("O3", "pbe", "optimize", ""),
                                             ("B2", "pbe0", "optimize", "scan\nbond 1 2 1.50 1.70 3\nend\n"), ("C2_1.24", "b3lyp", "optimize", "scan\nbond 1 2 1.15 1.55 5\nend\n"),
                                             ("MgO", "b3lyp", "optimize", "scan\nbond 1 2 1.65 1.95 4\nend\n"), ("CH2", "b3lyp", "optimize", "scan\nangle 2 1 3 90 120 4\nend\n")):
            c = (name, method, "6-31G*" if name != "B2" else "STO-3G")
            tag = "%s %s" % (" ".join(c), "scan" if extra else "optimisation")
            ref, quick = (run(exe, work, *c, k, env, extra, False, runtype) for k, env in (("pref", FULL), ("pquick", {})))
            if ref["rc"] != 0 or not ref["steps"]:
                fail("%s: the reference did not finish: %s" % (tag, ref["err"][-150:]))
                continue
            paths += 1
            a, b = ([(float(r[2]), r[3]) for r in x["scan"]] or [(x["e"], "yes")] for x in (ref, quick))
            de = max(abs(x[0] - y[0]) for x, y in zip(a, b)) if quick["rc"] == 0 and len(a) == len(b) else float("inf")
            ok = de < 5e-6 and [x[1] for x in a] == [x[1] for x in b]  # within the optimiser's own threshold
            print("%s %s: %d points, %d and %d steps, dE %.1e" % ("ok  " if ok else "FAIL", tag, len(a), len(ref["steps"]), len(quick["steps"]), de), flush=True)
            if not ok:
                fail(tag)
    print("%d cases, %d have no basis; compared: %s; small grid used in %d runs, given up in %d; %d paths"
          % (len(cases), missing, ", ".join("%s %d" % x for x in count.items()), small, again, paths))
    if count["atoms"] < 300 or min(count["stored"], count["moved"]) < 240 or small < 300 or again < 20 or paths < 6 or (fit and count["fit"] < 300):
        fail("too few cases reached their checks")
    print("%d failures" % bad)
    return 1 if bad else 0


sys.exit(main())
