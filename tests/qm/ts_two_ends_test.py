#!/usr/bin/env python3
"""qm_ts_two_ends: runtype ts from a reactant and a product (#1480).

    ts_two_ends_test.py ECCE_QM_EXE [--full] [--starts N] [--case NAME]

The ends are optimised first, then turned at random; every start must arrive
at the transition state that a plain search from a known structure finds:
energy within 1e-6 hartree, exactly one imaginary mode, and the mode leading
from reactant to product.  Default: small cases, two starts each; --full: all
cases, ten starts, a table.
"""
import argparse, math, os, random, re, subprocess, sys, tempfile, time


def tri(z, r, turn=0.0):
    return [(r * math.cos(math.radians(turn + 120 * k)), r * math.sin(math.radians(turn + 120 * k)), z) for k in range(3)]


def mol(symbols, xyz):
    return list(zip(symbols.split(), [tuple(map(float, x)) for x in xyz]))


# Planar diene (s-cis) with ethylene in the plane z = d above C1 and C4.
def diels_alder(kind):
    diene = [(0, 1.44, 0), (1.18, .70, 0), (1.18, -.70, 0), (0, -1.44, 0)]
    if kind == "ts":
        c = diene[:]; c[0], c[3] = (0, 1.42, .1), (0, -1.42, .1)
        ene = [(-1.55, .69, 1.55), (-1.55, -.69, 1.55)]
        h = [(-.95, 1.20, -.35), (.05, 2.50, .15), (2.10, 1.22, -.25), (2.10, -1.22, -.25), (.05, -2.50, .15), (-.95, -1.20, -.35),
             (-2.45, 1.25, 1.30), (-1.15, 1.25, 2.40), (-1.15, -1.25, 2.40), (-2.45, -1.25, 1.30)]
    elif kind == "r":
        c = diene
        ene = [(-1.6, .66, 3.0), (-1.6, -.66, 3.0)]
        h = [(-.93, .90, 0), (0, 2.52, 0), (2.12, 1.23, 0), (2.12, -1.23, 0), (0, -2.52, 0), (-.93, -.90, 0),
             (-2.52, 1.23, 3.0), (-.68, 1.23, 3.0), (-.68, -1.23, 3.0), (-2.52, -1.23, 3.0)]
    else:   # cyclohexene, boat
        c = [(0, 1.50, .35), (1.18, .67, 0), (1.18, -.67, 0), (0, -1.50, .35)]
        ene = [(-1.05, .78, 1.25), (-1.05, -.78, 1.25)]
        h = [(-.52, 1.86, -.54), (.40, 2.40, .84), (2.02, 1.22, -.38), (2.02, -1.22, -.38), (.40, -2.40, .84), (-.52, -1.86, -.54),
             (-2.07, 1.15, 1.06), (-.86, 1.14, 2.27), (-.86, -1.14, 2.27), (-2.07, -1.15, 1.06)]
    return mol("C C C C C C H H H H H H H H H H", c + ene + h)


CL_CH3CL = "Cl C Cl H H H"
CASES = {
    # name: (header, reactant, product, structure near the transition state, only with --full)
    "hcn": ("method hf\nbasis STO-3G\n", mol("C N H", [(0, 0, 0), (1.15, 0, 0), (-1.07, 0, 0)]),
            mol("C N H", [(0, 0, 0), (1.17, 0, 0), (2.17, 0, 0)]), mol("C N H", [(0, 0, 0), (1.18, 0, 0), (.80, 1.20, 0)]), False),
    "nh3": ("method hf\nbasis 6-31G*\n", mol("N H H H", [(0, 0, .3)] + tri(0, .94)), mol("N H H H", [(0, 0, -.3)] + tri(0, .94)),
            mol("N H H H", [(0, 0, 0)] + tri(0, .99)), False),
    # Symmetric exchange.  F- + CH3Cl has no barrier in a basis this small: both ends would optimise to CH3F + Cl-.
    "sn2": ("method hf\nbasis 3-21G\ncharge -1\n", mol(CL_CH3CL, [(0, 0, 0), (0, 0, 3.2), (0, 0, 5.05)] + tri(2.86, 1.03)),
            mol(CL_CH3CL, [(0, 0, 0), (0, 0, 1.85), (0, 0, 5.05)] + tri(2.19, 1.03)),
            mol(CL_CH3CL, [(0, 0, 0), (0, 0, 2.40), (0, 0, 4.80)] + tri(2.40, 1.07)), False),
    "ethane": ("method hf\nbasis STO-3G\n", mol("C C H H H H H H", [(0, 0, 0), (0, 0, 1.54)] + tri(-.38, 1.02) + tri(1.92, 1.02, 60)),
               mol("C C H H H H H H", [(0, 0, 0), (0, 0, 1.54)] + tri(-.38, 1.02) + tri(1.92, 1.02, -60)),
               mol("C C H H H H H H", [(0, 0, 0), (0, 0, 1.55)] + tri(-.38, 1.02) + tri(1.93, 1.02)), False),
    "hcn_b3lyp": ("method b3lyp\nbasis 6-31G*\n", None, None, None, True),
    "diels_alder": ("method hf\nbasis STO-3G\n", diels_alder("r"), diels_alder("p"), diels_alder("ts"), True),
}
CASES["hcn_b3lyp"] = (CASES["hcn_b3lyp"][0],) + CASES["hcn"][1:4] + (True,)


def block(name, atoms):
    return name + "\n" + "".join("%s %.10f %.10f %.10f\n" % ((s,) + tuple(x)) for s, x in atoms) + "end\n"


def run(exe, text):
    with tempfile.TemporaryDirectory() as work:
        inp = os.path.join(work, "in.qm")
        with open(inp, "w") as f:
            f.write(text)
        return subprocess.run([exe, inp], capture_output=True, text=True)


def last_geometry(out):
    rows = re.findall(r"^begin geometry[^\n]*\n(.*?)^end geometry", out, re.S | re.M)[-1].splitlines()
    return [(l.split()[1], tuple(float(c) for c in l.split()[2:5])) for l in rows]


def number(out, key):
    m = re.findall(r"^%s\s+(\S+)" % key, out, re.M)
    return float(m[-1]) if m else float("nan")


def turned(atoms, rnd):
    """A random rotation (unit quaternion) and shift."""
    q = [rnd.gauss(0, 1) for _ in range(4)]
    n = math.sqrt(sum(c * c for c in q))
    w, x, y, z = (c / n for c in q)
    R = [[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
         [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
         [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]]
    t = [rnd.uniform(-2, 2) for _ in range(3)]
    return [(s, tuple(sum(R[i][k] * v[k] for k in range(3)) + t[i] for i in range(3))) for s, v in atoms]


def case(exe, name, starts):
    head, reactant, product, near, _ = CASES[name]
    ends = []
    for atoms in (reactant, product):
        # a flat complex may stop at maxsteps: still an end good enough
        p = run(exe, "runtype optimize\nmaxsteps 40\n" + head + block("geometry", atoms))
        if "begin geometry" not in p.stdout:
            print("%-12s FAIL the end could not be optimised: %s" % (name, p.stderr[-200:]))
            return 1
        ends.append(last_geometry(p.stdout))
    ts = "runtype ts\nopt_conv tight\nmaxsteps 80\nconv_energy 1e-10\n" + head
    p = run(exe, ts + block("geometry", near))
    if p.returncode or number(p.stdout, "vib_imaginary") != 1:
        print("%-12s FAIL the reference search from the known structure: %s" % (name, p.stderr[-200:]))
        return 1
    e_ref, found, worst, t0 = number(p.stdout, "energy_total"), 0, 0.0, time.time()
    for seed in range(starts):
        rnd = random.Random("%s %d" % (name, seed))
        p = run(exe, ts + block("reactant", turned(ends[0], rnd)) + block("product", turned(ends[1], rnd)))
        fails = []
        if p.returncode:
            fails.append("exit status %d: %s" % (p.returncode, p.stderr[-300:]))
        else:
            de = number(p.stdout, "energy_total") - e_ref
            worst = max(worst, abs(de))
            if abs(de) > 1e-6:
                fails.append("energy differs from the known transition state by %.2e" % de)
            if number(p.stdout, "vib_imaginary") != 1:
                fails.append("%g imaginary modes" % number(p.stdout, "vib_imaginary"))
            if not re.search(r"^ts_note the imaginary mode leads from reactant to product", p.stdout, re.M):
                fails.append("overlap with the path %g" % number(p.stdout, "ts_direction_overlap"))
            if not re.search(r"^progress scan point=9/9", p.stdout, re.M):
                fails.append("no progress lines of the path")
        found += not fails
        for f in fails:
            print("    start %d: %s" % (seed, f))
    print("%-12s %s found %d of %d, largest difference %.1e hartree, %.1f s a start"
          % (name, "ok  " if found == starts else "FAIL", found, starts, worst, (time.time() - t0) / starts), flush=True)
    return found != starts


def refusals(exe):
    """No barrier, and another order of the atoms."""
    head, r, p, _, _ = CASES["hcn"]
    # well before the transition state, where the energy still rises
    bent = [("C", (0, 0, 0)), ("N", (1.16, 0, 0)), ("H", (-.45, 1.02, 0))]
    bad = 0
    a = run(exe, "runtype ts\n" + head + block("reactant", r) + block("product", bent))
    if a.returncode != 1 or "no barrier on the path" not in a.stderr or not re.search("^ts_no_barrier", a.stdout, re.M):
        bad += 1
        print("no barrier: FAIL exit status %d: %s" % (a.returncode, a.stderr[-200:]))
    b = run(exe, "runtype ts\n" + head + block("reactant", r) + block("product", [p[0], p[2], p[1]]))
    if b.returncode != 2 or "atom 2 is N in the reactant and H in the product" not in b.stderr:
        bad += 1
        print("another order: FAIL exit status %d: %s" % (b.returncode, b.stderr[-200:]))
    return bad


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("exe")
    ap.add_argument("--full", action="store_true")
    ap.add_argument("--starts", type=int)
    ap.add_argument("--case", choices=sorted(CASES))
    o = ap.parse_args()
    starts = o.starts or (10 if o.full else 2)
    names = [o.case] if o.case else [n for n in CASES if o.full or not CASES[n][4]]
    bad = 0 if o.case else refusals(o.exe)
    for n in names:
        bad += case(o.exe, n, starts)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
