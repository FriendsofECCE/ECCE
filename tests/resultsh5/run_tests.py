#!/usr/bin/env python3
"""results.h5 converters: invariants, round trips, and the size rule.

    tests/resultsh5/run_tests.py <ecce-results> [fixture-name ...]

For every fixture: convert -> trace(P S) = N and C'SC = 1 from the
canonical basis -> h5 write/read identical -> Molden export and re-import
(coefficients to 1e-10) -> results.h5 no larger than the sources it was
made from, plus TOLERANCE.

TOLERANCE: HDF5 spends roughly 0.2 kB on every group, dataset and
attribute list however small it is, about 4 kB for the ~20 objects of a
three-atom file.  Past that the compressed arrays win.  Source files that
are not parsed (the .chk/.gbw a fixture replaces) are only sized.
"""
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
FX = os.path.join(HERE, "fixtures")
TOLERANCE = 4096

# name -> (parsed inputs, extra files the h5 must also be smaller than)
FIXTURES = {
    "xtb_water": (["xtb_water.molden"], []),
    "xtb_ch2fcl": (["xtb_ch2fcl.molden"], []),
    "orca_water": (["orca_water.molden", "orca_water.hess"], []),
    "orca_hoi": (["orca_hoi.molden"], []),          # I: ECP, d, f
    "orca_hocl": (["orca_hocl.molden"], []),        # def2-TZVP: f on O and Cl
    "cp2k_ch2fcl": (["cp2k_ch2fcl.molden", "cp2k_ch2fcl.out"], []),   # GTH pseudopotentials, d on C F Cl, no Sym= lines
    "g16_water_b3lyp_freq": (["g16_water_b3lyp_freq.fchk"], []),
    "g16_water_hf_6d": (["g16_water_hf_6d.fchk"], []),
    "g16_hoi_def2svp": (["g16_hoi_def2svp.fchk"], []),
    "g16_hocl_def2tzvp_trimmed": (["g16_hocl_def2tzvp_trimmed.fchk"], []),
    # Cartesian d, f and g on O and F, no symmetry; 20 of the 125 orbitals kept
    "g16_hoof_cart_g_trimmed": (["g16_hoof_cart_g_trimmed.fchk"], []),
    # Orthonormal Slater functions; more about them in mopac_aux_test.py
    "mopac_ch2fcl": (["mopac_ch2fcl.aux"], []),
    "mopac_o2": (["mopac_o2.aux"], []),
    "mopac_co2_cosmo": (["mopac_co2_cosmo.aux"], []),
    "mopac_co2_bent": (["mopac_co2_bent.aux"], []),
    "mopac_n2o": (["mopac_n2o.aux"], []),
}


# What `ecce-results show` must report after converting a fixture, beyond the
# invariants: CP2K's output must contribute forces, charges and the GTH core charges;
# the core of iodine comes from the Molden and fchk files themselves.
EXPECT_SHOW = {"orca_hoi": ["ecp ECP: I(28 core)"], "g16_hoi_def2svp": ["ecp ECP: I(28 core)"],
               "cp2k_ch2fcl": ["gradient 0", "charges: mulliken", "ecp GTH:",
                               "C(GTH-PBE-q4, 2 core)", "Cl(GTH-PBE-q7, 10 core)", "H(GTH-PBE-q1, 0 core)"]}


# tr(PS) must be the electrons the cores leave: O 8, H 1, I 53 - 28.
VALENCE = {n: "valence electrons: tr(PS)=%s, charges left by the cores %d, molecule %+.6f" % v for n, v in {
    "orca_hoi": ("34.000000", 34, 0), "g16_hoi_def2svp": ("34.000000", 34, 0),
    "cp2k_ch2fcl": ("20.000000", 20, 0)}.items()}


def check_show(exe, name, ins):
    with tempfile.TemporaryDirectory() as tmp:
        h5 = os.path.join(tmp, "r.h5")
        for f in ins:
            subprocess.run([exe, "convert", os.path.join(FX, f), h5], check=True, stdout=subprocess.DEVNULL)
        out = subprocess.run([exe, "show", h5], stdout=subprocess.PIPE, text=True).stdout
    missing = [x for x in EXPECT_SHOW[name] if x not in out]
    for x in missing:
        print("FAIL %s: show lacks '%s'" % (name, x))
    return 1 if missing else 0


def check_v970(exe):
    """A file ECCE 9.7.0 stored gives every number 9.7.0's own ecce-results dumped from it."""
    old = open(os.path.join(FX, "v970_water.dump")).read().splitlines()
    r = subprocess.run([exe, "dump", os.path.join(FX, "v970_water.h5")], stdout=subprocess.PIPE, text=True)
    lost = [l[:60] for l in old if l not in r.stdout.splitlines()]
    print("== results.h5 of 9.7.0: %d of %d lines identical" % (len(old) - len(lost), len(old)))
    for l in lost:
        print("FAIL v970: " + l)
    return 1 if lost or not old or r.returncode else 0


def main():
    exe = os.path.abspath(sys.argv[1])
    names = sys.argv[2:] or sorted(FIXTURES)
    bad = 0
    for name in names:
        ins, refs = FIXTURES[name]
        with tempfile.TemporaryDirectory() as tmp:
            cmd = [exe, "selftest", tmp, str(TOLERANCE)] + [os.path.join(FX, f) for f in ins]
            if refs:
                cmd += ["--"] + [os.path.join(FX, f) for f in refs]
            r = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        print("== %s (exit %d)\n%s" % (name, r.returncode, r.stdout))
        if r.returncode != 0:
            bad += 1
        elif name in EXPECT_SHOW:
            bad += check_show(exe, name, ins)
        if name in VALENCE and VALENCE[name] not in r.stdout:
            print("FAIL %s: no line '%s'" % (name, VALENCE[name]))
            bad += 1
    if not sys.argv[2:]:
        bad += check_v970(exe)
    print("%d of %d fixtures failed" % (bad, len(names)))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
