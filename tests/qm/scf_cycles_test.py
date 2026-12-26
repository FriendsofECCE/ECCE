#!/usr/bin/env python3
"""qm_scf_cycles (#1544): few SCF cycles, and the energies of the slower program before.

    scf_cycles_test.py ECCE_QM_EXE

ferrocene: Pulay's method alone needed 40 cycles.
Two waters far apart: function pairs without overlap have no fitted integrals; they
must have twice the energy of one.
"""
import math, os, re, subprocess, sys, tempfile

def ferrocene():
    a = [("Fe", 0, 0, 0)]
    for z in (1.66, -1.66):
        for k in range(5):
            c, s = math.cos(2 * math.pi * k / 5), math.sin(2 * math.pi * k / 5)
            a += [("C", 1.21 * c, 1.21 * s, z), ("H", 2.29 * c, 2.29 * s, z)]
    return a

WATER = [("O", 0, 0, 0.1173), ("H", 0, 0.7572, -0.4692), ("H", 0, -0.7572, -0.4692)]

def apart(d):
    return WATER + [(s, x + d, y, z) for s, x, y, z in WATER]

fails = 0

def check(ok, what):
    global fails
    print("  %s %s" % ("ok  " if ok else "FAIL", what))
    fails += not ok

def run(exe, atoms, method, more=""):
    with tempfile.TemporaryDirectory() as d:
        deck = os.path.join(d, "a.qm")
        with open(deck, "w") as f:
            f.write("charge 0\nmultiplicity 1\nmethod %s\nbasis def2-SVP\nruntype gradient\n%sgeometry\n" % (method, more))
            for a in atoms:
                f.write("%s %.10f %.10f %.10f\n" % a)
            f.write("end\n")
        e = dict(os.environ, ECCE_QM_SECOND_START="off", OMP_NUM_THREADS="4")
        p = subprocess.run([exe, deck], capture_output=True, text=True, env=e)
    if p.returncode:
        sys.exit("ecce-qm failed: " + p.stderr[-500:])
    grad = re.search(r"begin gradient.*?\n(.*?)end gradient", p.stdout, re.S).group(1)
    return (float(re.search(r"^energy_total (\S+)", p.stdout, re.M).group(1)), len(re.findall(r"^progress scf cycle", p.stdout, re.M)),
            [[float(x) for x in l.split()[-3:]] for l in grad.splitlines() if not l.startswith("#")])

exe = sys.argv[1]
REF = {"pbe": -1649.6856862089}  # the program before, 40 cycles
E, n, g = run(exe, ferrocene(), "pbe", "density_fitting true\n")
check(abs(E - REF["pbe"]) < 1e-8, "ferrocene: %.10f, before %.10f" % (E, REF["pbe"]))
check(n <= 26, "ferrocene: %d cycles" % n)
check(max(abs(sum(a[c] for a in g)) for c in range(3)) < 1e-6, "ferrocene: the forces add up to zero")
one, n1, g1 = run(exe, WATER, "hf")
two, n2, g2 = run(exe, apart(400.0), "hf")
check(abs(two - 2 * one) < 1e-8, "two waters 400 Angstrom apart: %.10f, twice one %.10f" % (two, 2 * one))
check(max(abs(a - b) for u, v in zip(g2, g1 + g1) for a, b in zip(u, v)) < 1e-7, "and the same gradient")
one, n1, g1 = run(exe, WATER, "hf", "density_fitting true\n")
two, n2, g2 = run(exe, apart(400.0), "hf", "density_fitting true\n")
check(abs(two - 2 * one) < 1e-8, "the same with density fitting: %.10f, %.10f" % (two, 2 * one))
check(max(abs(a - b) for u, v in zip(g2, g1 + g1) for a, b in zip(u, v)) < 1e-7, "and the same gradient")
sys.exit(fails > 0)
