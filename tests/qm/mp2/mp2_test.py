#!/usr/bin/env python3
"""qm_mp2: MP2 energies in ecce-qm (#1570).

    mp2_test.py ECCE_QM_EXE [--filter REGEX]

Conventional and density-fitted RMP2/UMP2 against Psi4 (README.md), the
counterpoise-corrected HF dimer interaction from ghost runs, the frozen-core
count with an ECP, the choice of integrals, and the refusals: what MP2 is not
done with must say so before any SCF runs.
"""
import os, re, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
os.environ.setdefault("ECCE_BASIS_DIR", os.path.join(HERE, "..", "..", "..", "data", "admin", "basissets"))
TOL = 1e-6

_HF = [("F", -1.3651, 0.0, -0.0716), ("H", -0.4465, 0.0, 0.0606), ("F", 1.3651, 0.0, 0.0716), ("H", 1.6551, 0.8812, -0.1660)]
MOL = {  # multiplicity, atoms in angstrom (a fifth item marks a ghost)
    "water": (1, [("O", 0, 0, 0.1173), ("H", 0, 0.7572, -0.4692), ("H", 0, -0.7572, -0.4692)]),
    "methyl": (2, [("C", 0, 0, 0), ("H", 0, 1.079, 0), ("H", 0.9344, -0.5395, 0), ("H", -0.9344, -0.5395, 0)]),
    "oh": (2, [("O", 0, 0, 0), ("H", 0, 0, 0.9697)]),
    "hfdimer": (1, _HF),
    "hfA_ghB": (1, _HF[:2] + [a + ("ghost",) for a in _HF[2:]]),
    "hfB_ghA": (1, [a + ("ghost",) for a in _HF[:2]] + _HF[2:]),
    "hi": (1, [("H", 0, 0, 0), ("I", 0, 0, 1.609)]),
}
# Psi4 1.11, scf_type pk, frozen core unless "all"; DF with the BSE -RIFIT sets (README.md)
PSI4 = {
    ("water", "cc-pVDZ", "false", "true"): -76.2284380332,
    ("water", "cc-pVDZ", "false", "false"): -76.2307756172,
    ("water", "cc-pVDZ", "true", "true"): -76.2284228966,
    ("water", "cc-pVDZ", "true", "false"): -76.2307604362,
    ("water", "cc-pVTZ", "false", "true"): -76.3186344015,
    ("water", "cc-pVTZ", "true", "true"): -76.3186087311,
    ("water", "def2-SVP", "true", "true"): -76.1620382134,
    ("water", "6-31G*", "false", "true"): -76.1937183244,
    ("methyl", "cc-pVDZ", "false", "true"): -39.6904044619,
    ("methyl", "cc-pVDZ", "true", "true"): -39.6903716372,
    ("oh", "cc-pVDZ", "false", "true"): -75.5428219642,
    ("hfdimer", "cc-pVDZ", "false", "true"): -200.4518139494,
    ("hfdimer", "cc-pVDZ", "true", "true"): -200.4518044747,
    ("hfA_ghB", "cc-pVDZ", "false", "true"): -100.2218372405,
    ("hfA_ghB", "cc-pVDZ", "true", "true"): -100.2218331164,
    ("hfB_ghA", "cc-pVDZ", "false", "true"): -100.2237891033,
    ("hfB_ghA", "cc-pVDZ", "true", "true"): -100.2237853924,
}
# Water cc-pVDZ frozen core, conventional: the two spin parts (Psi4)
PSI4_SS, PSI4_OS, PSI4_SCF = -0.0507168939, -0.1509490860, -76.0267720534

exe = sys.argv[1]
pick = re.compile(sys.argv[sys.argv.index("--filter") + 1]) if "--filter" in sys.argv else re.compile("")
failures = []


def check(ok, text):
    print("  %s  %s" % ("ok  " if ok else "FAIL", text), flush=True)
    if not ok:
        failures.append(text)


def run(work, mol, basis="cc-pVDZ", extra="", method="mp2"):
    mult, at = MOL[mol]
    inp = os.path.join(work, "job.qm")
    with open(inp, "w") as f:
        f.write("multiplicity %d\nmethod %s\nbasis %s\nconv_energy 1e-11\n%s\ngeometry\n" % (mult, method, basis, extra))
        for a in at:
            f.write("%s %.6f %.6f %.6f%s\n" % (a[:4] + (" ghost" if len(a) > 4 else "",)))
        f.write("end\n")
    p = subprocess.run([exe, inp], capture_output=True, text=True, env=dict(os.environ, OMP_NUM_THREADS=os.environ.get("OMP_NUM_THREADS", "2")))
    return p.returncode, p.stdout, p.stderr


def val(out, key, idx=0):
    m = re.search(r"^%s\s+(.+)$" % key, out, re.M)
    return m.group(1).split()[idx] if m else None


def num(out, key):
    v = val(out, key)
    return float(v) if v is not None else float("nan")


def refused(work, what, mol, extra, method, words):
    if not pick.search(what):
        return
    rc, out, err = run(work, mol, "cc-pVDZ", extra, method)
    msg = (err + out).lower()
    check(rc != 0 and words.lower() in msg and "energy_total" not in out,
          "%s is refused (%s)" % (what, (err.strip().splitlines() or ["no message"])[-1][:110]))


def main():
    work = tempfile.mkdtemp(prefix="ecce-qm-mp2-")
    got = {}
    print("Energies against Psi4 (tolerance %.0e Eh)" % TOL)
    for (mol, basis, fit, fc), ref in PSI4.items():
        name = "%s %s %s %s" % (mol, basis, "df" if fit == "true" else "conv", "fc" if fc == "true" else "all")
        if not pick.search(name) and not mol.startswith("hf"):
            continue
        rc, out, err = run(work, mol, basis, "mp2_density_fitting %s\nfrozen_core %s" % (fit, fc))
        e = num(out, "energy_total")
        got[(mol, fit)] = e
        check(rc == 0 and abs(e - ref) < TOL, "%-26s %.10f  Psi4 %.10f  d %.1e" % (name, e, ref, e - ref))
        if name == "water cc-pVDZ conv fc":
            check(abs(num(out, "energy_mp2_same_spin") - PSI4_SS) < TOL and abs(num(out, "energy_mp2_opposite_spin") - PSI4_OS) < TOL,
                  "same-spin and opposite-spin parts")
            check(abs(num(out, "energy_scf") - PSI4_SCF) < TOL and val(out, "method") == "mp2" and val(out, "mp2") == "rmp2",
                  "energy_scf is HF; method mp2, rmp2")
            check(abs(num(out, "energy_mp2") - e) < 1e-12, "energy_mp2 = energy_total")
            check(val(out, "mp2_frozen_core", 1) == "1" and val(out, "mp2_integrals") == "exact", "one frozen orbital, exact integrals")
        if name == "methyl cc-pVDZ df fc":
            check(val(out, "reference") == "uhf" and val(out, "mp2") == "ump2", "an open shell without a prefix is UMP2")
            check(val(out, "mp2_integrals", 1) == "cc-pVDZ-RIFIT", "fitted with cc-pVDZ-RIFIT (%s)" % val(out, "mp2_integrals", 1))

    print("Counterpoise: HF dimer interaction from the ghost runs")
    for fit, refs in (("false", (-200.4518139494, -100.2218372405, -100.2237891033)),
                      ("true", (-200.4518044747, -100.2218331164, -100.2237853924))):
        try:
            de = got[("hfdimer", fit)] - got[("hfA_ghB", fit)] - got[("hfB_ghA", fit)]
        except KeyError:
            continue
        ref = refs[0] - refs[1] - refs[2]
        check(abs(de - ref) < TOL, "%s: %.3f kJ/mol, Psi4 %.3f" % ("DF" if fit == "true" else "conventional", de * 2625.4996, ref * 2625.4996))

    if pick.search("integrals choice"):
        print("Which integrals")
        rc, out, err = run(work, "water", "6-31G*")
        check(rc == 0 and val(out, "mp2_integrals") == "exact" and val(out, "mp2_integrals_note") is not None,
              "auto with 6-31G*: exact integrals and a note why")
        rc, out, err = run(work, "water", "6-31G*", "mp2_density_fitting true")
        check(rc != 0 and "correlation-fitting" in err, "mp2_density_fitting true with 6-31G* is an error")
        rc, out, err = run(work, "water", "cc-pVDZ")
        check(rc == 0 and val(out, "mp2_integrals") == "fitted", "auto with cc-pVDZ: fitted")

    if pick.search("ecp frozen core"):
        print("Frozen core with an ECP")
        rc, out, err = run(work, "hi", "def2-SVP")
        # I: Kr core (36 electrons) less the 28 the ECP replaces = 4 orbitals; H none
        check(rc == 0 and val(out, "mp2_frozen_core", 1) == "4", "HI def2-SVP freezes 4 orbitals (%s)" % val(out, "mp2_frozen_core", 1))

    print("Refusals")
    refused(work, "romp2 for a doublet", "methyl", "", "romp2", "restricted open-shell")
    refused(work, "runtype optimize", "water", "runtype optimize", "mp2", "single-point")
    refused(work, "runtype frequency", "water", "runtype frequency", "mp2", "no MP2 gradient")
    refused(work, "runtype gradient", "water", "runtype gradient", "mp2", "no MP2 gradient")
    refused(work, "solvent", "water", "solvent water", "mp2", "solvent")
    refused(work, "dispersion d3bj", "water", "dispersion d3bj", "mp2", "dispersion")
    refused(work, "excited states", "water", "excited_states 3", "mp2", "excited_states")
    refused(work, "polarizability", "water", "polarizability true", "mp2", "polarizability")
    refused(work, "virtuals ivo", "water", "virtuals ivo", "mp2", "canonical")

    print("%d failure(s)" % len(failures))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
