#!/usr/bin/env python3
"""The Rate box, Fit Morse, Isotope Pattern and Fragment orbitals start their
helper programs and read the answers (#1528), with ECCE and the calculations
below a folder whose name has a space and letters outside ASCII.

  run_tests.py <helper_run> [<installed ECCE tree>]

The tree is $ECCE_TEST_HOME when not given; without either the test SKIPs (77).
The expected numbers are those of Linux; every system must give them.
"""
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
EXAMPLES = os.path.join(REPO, "data", "client", "examples")
SN2 = os.path.join(EXAMPLES, "workflows", "sn2-cl-ch3br")
FIX = os.path.join(REPO, "tests", "fragorb_h5", "fixtures")
CALCS = [os.path.join(SN2, "g16-reactant", "stored", "sn2_reactant"),
         os.path.join(SN2, "g16-qst3", "stored", "sn2_qst3"),
         os.path.join(SN2, "g16-product", "stored", "sn2_product"),
         os.path.join(EXAMPLES, "computational", "h2-dissociation", "orca-h2_ccsd_scan",
                      "stored", "h2_ccsd_scan")]
FRAGMENTS = [os.path.join(FIX, n) for n in ("crco6", "cr", "co6")]
WINDOWS = os.name == "nt"

# name: (value, relative tolerance) or a text the answer holds.  ecce-thermo
# prints energies to 1e-6 hartree, which is 0.1 % in a rate constant.
EXPECTED = {
    "rate.barrier_kJ_per_mol": (25.701, 3e-4),
    "rate.k_eckart": (2.71586e8, 4e-3),
    "rate.refusal": "Åsa Öberg/sn2_qst3-missing: no calculation found",
    "morse.De_eV": (4.8306, 1e-4),
    "morse.omega_e": (4665.3, 1e-4),
    "morse.bond": "H1–H2",
    "isotopes.monoisotopic": (112.00798, 1e-7),
    "isotopes.average": (112.55706, 1e-7),
    "isotopes.peaks": (6, 0),
    "fragorb.homo_eV": (-9.63436, 1e-5),
    "fragorb.homo_largest_share": (0.324106, 1e-4),
    "fragorb.levels": (199, 0),
    "fragorb.fragment_levels": (199, 0),
}


def link(target, name):
    if WINDOWS:
        import _winapi
        _winapi.CreateJunction(target, name)
    else:
        os.symlink(target, name)


def main():
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    driver = os.path.abspath(sys.argv[1])
    tree = sys.argv[2] if len(sys.argv) > 2 else os.environ.get("ECCE_TEST_HOME")
    if not tree:
        print("SKIP: no installed tree (ECCE_TEST_HOME)")
        return 77
    work = tempfile.mkdtemp(prefix="helpers-")
    base = os.path.join(work, "Åsa Öberg")
    home = os.path.join(base, "ecce")
    os.mkdir(base)
    link(os.path.abspath(tree), home)
    fails = 0
    try:
        args = []
        for c in CALCS + FRAGMENTS:
            to = os.path.join(base, os.path.basename(c))
            shutil.copytree(c, to)
            args.append(to.replace(os.sep, "/"))
        # both spellings of a local address: file://C:/dir and file:///C:/dir
        for i in range(len(CALCS)):
            args[i] = "file://" + ("/" if WINDOWS and i % 2 else "") + args[i]
        user = os.path.join(base, "user")
        os.mkdir(user)
        env = dict(os.environ, ECCE_HOME=home.replace(os.sep, "/"), HOME=user,
                   ECCE_REALUSERHOME=user, ECCE_REALUSER="tester",
                   XDG_CACHE_HOME=os.path.join(user, ".cache"))
        r = subprocess.run([driver] + args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                           env=env, timeout=600)
        text = r.stdout.decode("utf-8", "replace").replace("\r\n", "\n")
        print(text, end="")
        got = dict(ln.split(" ", 1) for ln in text.splitlines() if " " in ln)
        for name, want in EXPECTED.items():
            have = got.get(name, "")
            if isinstance(want, str):
                ok = want in have
            else:
                try:
                    ok = abs(float(have) - want[0]) <= want[1] * abs(want[0])
                except ValueError:
                    ok = False
            print("%s %s: %s, expected %s" % ("ok  " if ok else "FAIL", name, have or "nothing",
                                              want if isinstance(want, str) else want[0]))
            fails += not ok
        if r.returncode:
            print("FAIL helper_run ended with status", r.returncode)
            fails += 1
    finally:
        (os.rmdir if WINDOWS else os.unlink)(home)   # the link, not the tree
        shutil.rmtree(work, ignore_errors=True)
    print("FAILED %d" % fails if fails else "PASSED")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
