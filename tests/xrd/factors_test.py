#!/usr/bin/env python3
"""ecce-xrd factors: f and Lorentz-polarisation factor against 2 theta (#992).

    tests/xrd/factors_test.py

 1. LP of a single crystal and of a powder equal closed values worked out here
    at 2 theta = 30, 60, 90, 120 degrees, and the powder one is the LP of the pattern.
 2. f at s = 0 is the electron count (Z, or Z minus the charge) and f falls with s;
    f equals gemmi's IT92 value where gemmi is installed.
 3. The CLI table, --json and --csv agree; an ion not in the table falls back, saying so.
Exit 77 (skip) without numpy.
"""
import csv
import json
import math
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(ROOT, "scripts"))
try:
    import numpy as np
except ImportError:
    print("SKIP: numpy is not installed")
    sys.exit(77)
try:
    import gemmi
except ImportError:
    gemmi = None
import ecce_xrd as xrd  # noqa: E402

TOOL = os.path.join(ROOT, "scripts", "ecce_xrd.py")
failures = []


def check(ok, what, detail=""):
    print(("ok   " if ok else "FAIL ") + what + ("" if ok else "   " + str(detail)))
    if not ok:
        failures.append(what)


# closed values: 2t = 30 -> (1 + cos^2 30)/sin 30 = 1.75/0.5 = 3.5; 60 -> 1.25/(sqrt3/2);
# 90 -> 1/1; 120 -> 1.25/(sqrt3/2); powder: 2t = 60 -> 1.25/(0.25 cos 30) ...
for tt in (30, 60, 90, 120):
    c = math.cos(math.radians(tt)) ** 2
    th = math.radians(tt / 2)
    single = (1 + c) / math.sin(math.radians(tt))
    powder = (1 + c) / (math.sin(th) ** 2 * math.cos(th))
    check(abs(float(xrd.lp_single(tt)) - single) < 1e-12, "LP single crystal at %d" % tt)
    check(abs(float(xrd.lp_powder(tt)) - powder) < 1e-12, "LP powder at %d" % tt)
check(abs(float(xrd.lp_single(30)) - 3.5) < 1e-12, "LP single at 30 is 3.5")
check(abs(float(xrd.lp_single(90)) - 1.0) < 1e-12, "LP single at 90 is 1")
check(abs(float(xrd.lp_powder(60)) - 1.25 / (0.25 * math.sqrt(3) / 2)) < 1e-12, "LP powder at 60")

# the powder pattern uses the same LP
lat, sym, frac, occ = xrd.read_periodic(os.path.join(ROOT, "tests", "fixtures", "cif", "nacl.cif"))
r = xrd.reflection_steps(lat, sym, frac, occ, (2, 0, 0), 1.5406)
check(abs(r["LP"] - float(xrd.lp_powder(r["two_theta"]))) < 1e-9, "powder LP is that of the pattern")

zs = {"Na+": 10, "Cl-": 18, "Mg2+": 10, "O2-": 10, "Fe": 26, "K+": 18}
c = xrd.factor_curves(list(zs), np.array([0.001, 40.0, 100.0]), 1.5406)
for k, z in zs.items():
    f = c["f"][k]
    check(abs(f[0] - z) < 0.05 and f[0] > f[1] > f[2] > 0, "f of %s: %d electrons at 2t = 0, falling" % (k, z), f)
if gemmi:
    s = c["s"][1]
    for k, (el, q) in {"Cl-": ("Cl", -1), "Mg2+": ("Mg", 2), "Fe": ("Fe", 0)}.items():
        want = gemmi.IT92_get_exact(gemmi.Element(el), q).calculate_sf(s * s)
        check(abs(c["f"][k][1] - want) < 2e-3, "f of %s equals gemmi's" % k)
check(abs(c["s"][1] - math.sin(math.radians(20)) / 1.5406) < 1e-12, "s = sin(theta)/lambda")


def run(*args):
    return subprocess.run([sys.executable, TOOL, "factors"] + list(args), capture_output=True, encoding="utf-8")


p = run("--species", "Na+,Cl-", "--tt-min", "10", "--tt-max", "60", "--step", "10", "--json")
j = json.loads(p.stdout)
check(p.returncode == 0 and j["species"] == ["Na+", "Cl-"] and len(j["rows"]) == 6, "--json", p.stderr)
check(abs(j["rows"][1][4] - float(xrd.lp_single(20))) < 1e-9, "json LP column")
with tempfile.TemporaryDirectory() as tmp:
    out = os.path.join(tmp, "f.csv")
    p = run("--species", "K+ Cl-", "--source", "mo", "--tt-min", "10", "--tt-max", "30", "--step", "10", "--out", out)
    rows = list(csv.reader(open(out)))
    check(p.returncode == 0 and rows[0][2:4] == ["f_K+", "f_Cl-"] and len(rows) == 4 and "0.7093" in p.stdout,
          "CSV, Mo source", p.stderr)
    check("f_K+" not in p.stdout, "with --out the table is not printed as well")
p = run("--species", "Fe3+")
check(p.returncode == 0 and "neutral atom Fe" in p.stderr, "an ion not in the table falls back and says so")
check(run("--tt-min", "0").returncode == 1, "2 theta from zero is refused in words")
print("%d failure(s)" % len(failures))
sys.exit(1 if failures else 0)
