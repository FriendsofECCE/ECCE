#!/usr/bin/env python3
"""qm_density_fitting (#1472): Coulomb and exchange with a fitting set.

    df_test.py ECCE_QM_EXE

* Fitted Hartree-Fock energies equal ORCA 6.1.1's RI-JK with the same set
  (df_oracle.json; def2/JK, cc-pVTZ/JK) to 1e-8 Eh.  For B3LYP and PBE0 the
  grids differ, so the difference fitted - exact is compared.
* Relative energies: the fitting error of reactions stays below 1 kJ/mol for
  every orbital set that is allowed.
* RHF, UHF, ROHF and Kohn-Sham run; the output names the set.
* A basis without a suitable set, an element outside the set and Cartesian d
  functions are refused by name, never fitted with something else.
"""
import json, os, re, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from molecules import MOLECULES

KJ = 2625.4996
fails = 0

def check(ok, what):
    global fails
    print("  %s %s" % ("ok  " if ok else "FAIL", what), flush=True)
    fails += not ok

def run(exe, work, charge, mult, atoms, method, basis, fit, extra=""):
    deck = os.path.join(work, "x.qm")
    with open(deck, "w") as f:
        f.write("charge %d\nmultiplicity %d\nmethod %s\nbasis %s\nlocalise false\nmaxiter 300\ndensity_fitting %s\n%sgeometry\n"
                % (charge, mult, method, basis, "true" if fit else "false", extra))
        for a in atoms:
            f.write("%s %.10f %.10f %.10f\n" % tuple(a))
        f.write("end\n")
    p = subprocess.run([exe, deck], capture_output=True, text=True)
    e, c = re.search(r"^energy_total\s+(\S+)", p.stdout, re.M), re.search(r"^converged\s+yes", p.stdout, re.M)
    s = re.search(r"^density_fitting\s+(\S+)", p.stdout, re.M)
    note = re.search(r"^density_fitting_note small gap.*another SCF solution is possible", p.stdout, re.M)
    return dict(note=note is not None, energy=float(e[1]) if e and c else None, set=s and s[1], rc=p.returncode, err=p.stderr)

def line(*z):
    return [(s, 0, 0, p) for s, p in z]

def main():
    exe = os.path.abspath(sys.argv[1])
    oracle = json.load(open(os.path.join(HERE, "df_oracle.json")))
    with tempfile.TemporaryDirectory() as work:
        print("against ORCA RI-JK")
        n = 0
        for key in sorted(k for k in oracle if k.endswith("|1") and not k.startswith("dats")):
            mol, method, basis, _ = key.split("|")
            q, mult, atoms = MOLECULES[mol]
            m = ("u" if mult > 1 else "") + method.lower()
            fit = run(exe, work, q, mult, atoms, m, basis, True)
            want = "cc-pVTZ-JKFIT" if basis == "cc-pVTZ" else "def2-universal-JKFIT"
            if fit["energy"] is None or fit["set"] != want:
                check(False, "%s: energy %s, set %s %s" % (key, fit["energy"], fit["set"], fit["err"][-200:]))
                continue
            n += 1
            if method == "HF":
                d = fit["energy"] - oracle[key]
                check(abs(d) < 1e-8, "%-8s HF/%-10s fitted energy - ORCA's %+.1e Eh" % (mol, basis, d))
            else:
                exact = run(exe, work, q, mult, atoms, m, basis, False)
                d, o = fit["energy"] - exact["energy"], oracle[key] - oracle[key[:-1] + "0"]
                check(exact["set"] is None and abs(d - o) < 1e-6 and d != 0.0,
                      "%-8s %s/%-10s fitted - exact %+.2e, ORCA %+.2e Eh" % (mol, method, basis, d, o))
        check(n >= 40, "%d ORCA cases compared" % n)

        print("reactions, fitted - exact (kJ/mol)")
        mols = {"H2": line(("H", 0), ("H", .743)), "CO": MOLECULES["co"][2], "CO2": line(("O", -1.165), ("C", 0), ("O", 1.165)),
                "N2": line(("N", 0), ("N", 1.10)), "HF": MOLECULES["hf"][2], "F2": line(("F", 0), ("F", 1.41)),
                "H2O": MOLECULES["h2o"][2], "NH3": MOLECULES["nh3"][2], "CH3OH": MOLECULES["ch3oh"][2]}
        rx = {"CO+H2O=CO2+H2": {"CO": -1, "H2O": -1, "CO2": 1, "H2": 1}, "N2+3H2=2NH3": {"N2": -1, "H2": -3, "NH3": 2},
              "CO+2H2=CH3OH": {"CO": -1, "H2": -2, "CH3OH": 1}, "H2+F2=2HF": {"H2": -1, "F2": -1, "HF": 2}}
        for basis in ALLOWED:
            for method in ("hf", "b3lyp"):
                err = {m: run(exe, work, 0, 1, a, method, basis, True)["energy"] - run(exe, work, 0, 1, a, method, basis, False)["energy"]
                       for m, a in mols.items()}
                d = {r: KJ * sum(c * err[m] for m, c in s.items()) for r, s in rx.items()}
                check(max(map(abs, d.values())) < 1.0, "%-11s %-6s %s" % (basis, method, "  ".join("%s %+.2f" % x for x in d.items())))

        print("references")
        for method in ("rohf", "uhf", "rob3lyp", "ub3lyp"):
            f, x = (run(exe, work, *MOLECULES["o2"], method, "def2-SVP", k) for k in (True, False))
            check(f["energy"] is not None and f["set"] and 0 < abs(f["energy"] - x["energy"]) < 3e-4,
                  "O2 %s fitted - exact %+.1e" % (method, (f["energy"] or 9e9) - x["energy"]))

        print("note on another SCF solution")
        for name, atoms, method, want in (("H2 at 2.5 A", line(("H", 0), ("H", 2.5)), "hf", True), ("H2 at 2.5 A", line(("H", 0), ("H", 2.5)), "b3lyp", True),
                                          ("H2", mols["H2"], "hf", False), ("LiF", MOLECULES["lif"][2], "hf", False), ("LiF", MOLECULES["lif"][2], "b3lyp", False),
                                          ("benzene", MOLECULES["benzene"][2], "b3lyp", False), ("H2 at 2.5 A, exact", line(("H", 0), ("H", 2.5)), "hf", None)):
            r = run(exe, work, 0, 1, atoms, method, "6-31G*", want is not None)
            check(r["energy"] is not None and r["note"] == bool(want), "%s %s: %s" % (name, method, "note" if r["note"] else "no note"))
        print("refused")
        h2o = MOLECULES["h2o"]
        for what, args, words in (
                ("6-311++G**", (*h2o, "hf", "6-311++G**", True), "no fitting set is known to suit the basis '6-311++G**'"),
                ("STO-6G", (*h2o, "hf", "STO-6G", True), "no fitting set is known to suit the basis 'STO-6G'"),
                ("LiF with cc-pVTZ", (0, 1, [("Li", 0, 0, 0), ("Li", 0, 0, 2.7)], "hf", "cc-pVTZ", True), "'cc-pVTZ-JKFIT' has no functions for element Li"),
                ("Cartesian d", (*h2o, "hf", "6-31G*", True, "spherical false\n"), "density fitting needs spherical d")):
            r = run(exe, work, *args)
            check(r["rc"] == 2 and r["energy"] is None and words in r["err"], "%s: %s" % (what, r["err"].strip()[-160:]))
    print("%d failures" % fails)
    sys.exit(1 if fails else 0)

ALLOWED = ["STO-3G", "3-21G", "6-31G", "6-31G*", "6-31+G*", "6-311G*", "cc-pVDZ", "aug-cc-pVDZ", "cc-pVTZ", "def2-SVP", "def2-TZVP"]
main()
