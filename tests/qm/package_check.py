#!/usr/bin/env python3
"""Run a packaged ecce-qm on the lab set and compare with tests/qm/oracle.json.

    package_check.py ECCE_QM_EXE BASIS_DIR [--max-mb N] [--all-cores]

Water and the lab molecules (C2, O2 triplet ROKS, He2 at 3.0 A, HF, CO), all
B3LYP/6-31G*, against the ORCA energies; exit 1 on a difference above 1e-5 Eh or
an unconverged run.  Prints the platform, the executable's size and whether
it is stripped (Linux/macOS: no symbol table beyond the dynamic one).
--all-cores: benzene must use more than one core and give the same energy and
gradient as on one (#1200); and the grid loops are the ones for this processor,
with the plain ones (ECCE_QM_SIMD=base) giving the same result (#1473).
"""
import json, os, platform, subprocess, sys, tempfile, time

HERE = os.path.dirname(os.path.abspath(__file__))


def write_input(ent, path):
    with open(path, "w") as f:
        f.write("title %s\ncharge %d\nmultiplicity %d\nmethod %s%s\nbasis %s\ngeometry\n" % (
            ent["molecule"], ent["charge"], ent["multiplicity"], ent["reference"], ent["method"], ent["basis"]))
        for a in ent["atoms"]:
            f.write("%s %.10f %.10f %.10f\n" % tuple(a))
        f.write("end\n")


def parse_output(path):
    res, grad = {}, None
    for line in open(path):
        t = line.split()
        if t[:2] == ["begin", "gradient"]:
            res["grad"] = grad = []
        elif t[:2] == ["end", "gradient"]:
            grad = None
        elif grad is not None and t:
            grad += [float(x) for x in t[2:5]]
        elif t and t[0] == "energy_total":
            res["energy"] = float(t[1])
        elif t and t[0] == "threads":
            res["threads"] = int(t[1])
        elif t and t[0] == "converged":
            res["converged"] = t[1] == "yes"
    return res

CASES = ["h2o_6-31gs_b3lyp_r", "c2_6-31gs_b3lyp_r", "o2_6-31gs_b3lyp_ro",
         "he2_6-31gs_b3lyp_r", "hf_6-31gs_b3lyp_r", "co_6-31gs_b3lyp_r"]
TOL = 1e-5


def run_threads(exe, basis, tmp, n, simd=None):
    """Benzene gradient on n threads (None: the program's default): the parsed
    output, wall seconds and CPU seconds (0 on Windows)."""
    sys.path.insert(0, HERE)
    from molecules import MOLECULES
    env = {k: v for k, v in os.environ.items() if k not in ("OMP_NUM_THREADS", "ECCE_QM_SIMD")}
    if simd:
        env["ECCE_QM_SIMD"] = simd
    if n:
        env["OMP_NUM_THREADS"] = str(n)
    deck, out = os.path.join(tmp, "bz.in"), os.path.join(tmp, "bz%s.out" % n)
    with open(deck, "w") as f:
        f.write("title benzene\nmethod b3lyp\nbasis 6-31G*\nruntype gradient\ngeometry\n")
        for a in MOLECULES["benzene"][2]:
            f.write("%s %.10f %.10f %.10f\n" % tuple(a))
        f.write("end\n")
    t0, c0 = time.time(), os.times()
    p = subprocess.run([exe, "-v", "--basis-dir", basis, "-o", out, deck], env=env, check=True, stderr=subprocess.PIPE, text=True)
    c1 = os.times()
    res = parse_output(out)
    res["loops"] = next((l.split()[2] for l in p.stderr.splitlines() if l.startswith("grid loops: ")), "not named")
    return res, time.time() - t0, c1[2] + c1[3] - c0[2] - c0[3]


def check_cores(exe, basis):
    if (os.cpu_count() or 1) < 2:
        print("all cores: this machine has one, not checked")
        return 1
    with tempfile.TemporaryDirectory() as tmp:
        one, w1, c1 = run_threads(exe, basis, tmp, 1)
        full, wn, cn = run_threads(exe, basis, tmp, None)
        plain, wp, _ = run_threads(exe, basis, tmp, None, "base")
    if len(one.get("grad", [])) != 36 or len(full.get("grad", [])) != 36:
        print("FAIL all cores: no gradient in the output")
        return 1
    de = abs(one["energy"] - full["energy"])
    dg = max(abs(a - b) for a, b in zip(one["grad"], full["grad"]))
    # CPU above wall time is what more than one busy core looks like
    busy = cn > 1.3 * wn if cn > 0 else w1 > 1.3 * wn
    ok = one["threads"] == 1 and full["threads"] > 1 and busy and de < 1e-8 and dg < 1e-7
    print("benzene gradient: 1 thread %.1f s; %d threads %.1f s (CPU/wall %.2f); dE %.1e, dgrad %.1e  %s" % (
        w1, full["threads"], wn, cn / wn, de, dg, "ok" if ok else "FAIL"))
    from cpu_loops import expected
    de = abs(plain["energy"] - full["energy"])
    dg = max(abs(a - b) for a, b in zip(plain["grad"], full["grad"]))
    ok2 = full["loops"] == expected() and plain["loops"] == "base" and de < 1e-8 and dg < 1e-7
    print("grid loops: %s %.1f s (expected here: %s), %s %.1f s; dE %.1e, dgrad %.1e  %s" % (
        full["loops"], wn, expected(), plain["loops"], wp, de, dg, "ok" if ok2 else "FAIL"))
    return (not ok) + (not ok2)


def main():
    exe, basis = sys.argv[1], sys.argv[2]
    maxmb = float(sys.argv[sys.argv.index("--max-mb") + 1]) if "--max-mb" in sys.argv else None
    oracle = json.load(open(os.path.join(HERE, "oracle.json")))
    size = os.path.getsize(exe) / 1e6
    print("%s %s: %s is %.1f MB" % (platform.system(), platform.machine(), exe, size))
    bad = 0
    if maxmb is not None and size > maxmb:
        print("FAIL: larger than %g MB, so not stripped" % maxmb)
        bad += 1
    with tempfile.TemporaryDirectory() as tmp:
        for key in CASES:
            ent = oracle[key]
            deck = os.path.join(tmp, key + ".in")
            out = os.path.join(tmp, key + ".out")
            write_input(ent, deck)
            r = subprocess.run([exe, "--basis-dir", basis, "-o", out, deck],
                               stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
            res = parse_output(out) if os.path.exists(out) else {}
            want = ent["orca"]["energy"]
            got = res.get("energy")
            ok = got is not None and res.get("converged") and abs(got - want) < TOL
            print("%-24s ecce-qm %s  ORCA %.8f  diff %s  %s" % (
                key, "%.8f" % got if got is not None else "-", want,
                "%.2e" % (got - want) if got is not None else "-", "ok" if ok else "FAIL " + r.stdout[-200:]))
            bad += not ok
    if "--all-cores" in sys.argv:
        bad += check_cores(exe, basis)
    sys.exit(1 if bad else 0)


main()
