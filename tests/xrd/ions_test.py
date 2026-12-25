#!/usr/bin/env python3
"""Ion scattering factors of ecce-xrd (#992).

    tests/xrd/ions_test.py

 1. The ion table equals the IT92 coefficients of gemmi, for the nine ions.
 2. KCl 111 is nearly zero with K+ / Cl- (less than with atoms); 200 stays strong.
 3. --ions auto reads the charge from a CIF type symbol (Na1+); typed charges work.
Exit 77 (skip) without numpy or gemmi.
"""
import os
import re
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(ROOT, "scripts"))
try:
    import numpy as np
    import gemmi
except ImportError:
    print("SKIP: numpy or gemmi is not installed")
    sys.exit(77)
import xrd_arrays as xrd  # noqa: E402

CIF = os.path.join(ROOT, "tests", "fixtures", "cif")
TOOL = os.path.join(ROOT, "scripts", "ecce_xrd.py")
failures = []


def check(ok, what, detail=""):
    print(("ok   " if ok else "FAIL ") + what + ("" if ok else "   " + str(detail)))
    if not ok:
        failures.append(what)


ions = [("K", 1), ("Cl", -1), ("Na", 1), ("O", -2), ("Mg", 2), ("Li", 1), ("Br", -1), ("Ca", 2), ("F", -1)]
s = np.linspace(0, 1.0, 21)
for el, q in ions:
    key = xrd.ion_key(el, q)
    ref = gemmi.IT92_get_exact(gemmi.Element(el), q)
    want = [ref.calculate_sf(v * v) for v in s]
    check(key != el and np.allclose(xrd.form_factor(key, s), want, atol=2e-3), "f of " + key)
check(xrd.ion_key("Fe", 3) == "Fe", "no table entry: neutral atom")


def f2(path, hkl, ions):
    lat, sym, frac, occ = xrd.read_periodic(path, ions)
    return xrd.reflection_steps(lat, sym, frac, occ, hkl, 1.5406)["F"]


kcl = os.path.join(CIF, "kcl.cif")
neutral = f2(kcl, (1, 1, 1), "none")
ion = f2(kcl, (1, 1, 1), "K=1,Cl=-1")
f200 = f2(kcl, (2, 0, 0), "K=1,Cl=-1")
check((ion / f200) ** 2 < 0.005 and ion < neutral, "KCl 111: below 0.5 % of 200, lower than with atoms", (neutral, ion, f200))
check(f200 > 50, "KCl 200 stays strong")
check(f2(kcl, (2, 0, 0), "K=1,Cl=-1") != f2(kcl, (2, 0, 0), "none"), "ions change 200")
check(f2(kcl, (1, 1, 1), "auto") == neutral, "auto without charges in the file: atoms")

with tempfile.TemporaryDirectory() as tmp:
    text = open(os.path.join(CIF, "nacl.cif")).read()
    text = re.sub(r"(?m)^(\s*Na\d*\s+)Na\b", r"\1Na1+", text)
    text = re.sub(r"(?m)^(\s*Cl\d*\s+)Cl\b", r"\1Cl1-", text)
    path = os.path.join(tmp, "nacl_ions.cif")
    open(path, "w").write(text)
    lat, sym, frac, occ = xrd.read_periodic(path, "auto")
    check(set(sym) == {"Na+", "Cl-"}, "auto: charges from the type symbols", set(sym))
    check(set(xrd.read_periodic(path, "none")[1]) == {"Na", "Cl"}, "none: neutral atoms")
    p = subprocess.run([sys.executable, TOOL, "reflection", path, "1", "1", "1", "--ions", "auto"],
                       capture_output=True, encoding="utf-8")
    check(p.returncode == 0 and "Cl-" in p.stdout, "CLI --ions auto", p.stderr)
bad = subprocess.run([sys.executable, TOOL, "reflection", kcl, "1", "1", "1", "--ions", "K=x"],
                     capture_output=True, encoding="utf-8")
check(bad.returncode == 1 and "--ions" in bad.stderr, "a bad --ions is said in words", bad.stderr)

print("%d failure(s)" % len(failures))
sys.exit(1 if failures else 0)
