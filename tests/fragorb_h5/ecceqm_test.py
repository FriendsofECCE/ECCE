#!/usr/bin/env python3
"""ecce-fragorb on ECCE-QM's own results.h5 (#201): a donor-acceptor molecule
from two closed shells, and ethane from two restricted open-shell radicals.

Usage: ecceqm_test.py ECCE-QM ECCE-FRAGORB [WORKDIR]"""
import json, os, subprocess, sys, tempfile

QM, FRAGORB = sys.argv[1:3]
NH3 = [("N", 0.0, 0.0, 0.73), ("H", 0.95, 0.0, 1.09), ("H", -0.475, 0.8227, 1.09), ("H", -0.475, -0.8227, 1.09)]
BH3 = [("B", 0.0, 0.0, -0.93), ("H", -1.17, 0.0, -1.24), ("H", 0.585, 1.0133, -1.24), ("H", 0.585, -1.0133, -1.24)]
UP = [("C", 0.0, 0.0, 0.765), ("H", 1.02, 0.0, 1.16), ("H", -0.51, 0.8833, 1.16), ("H", -0.51, -0.8833, 1.16)]
DOWN = [(s, -x, -y, -z) for s, x, y, z in UP]
failed = 0


def check(ok, text):
    global failed
    print(("ok   " if ok else "FAIL ") + text)
    failed += not ok


def run(top, name, atoms, method, mult=1):
    d = os.path.join(top, name)
    os.makedirs(d)
    with open(os.path.join(d, "ecce.qmin"), "w") as f:
        f.write("method %s\nbasis sto-3g\ncharge 0\nmultiplicity %d\ngeometry\n" % (method, mult))
        f.writelines("  %s %.6f %.6f %.6f\n" % a for a in atoms)
        f.write("end\n")
    r = subprocess.run([QM, "--results", "results.h5", "ecce.qmin"], cwd=d, capture_output=True, text=True, timeout=300)
    check(r.returncode == 0 and os.path.exists(os.path.join(d, "results.h5")),
          name + ": ECCE-QM ran and wrote results.h5 " + r.stderr[-300:])
    return d


def analyse(*folders):
    r = subprocess.run([FRAGORB, "analyse"] + list(folders) + ["--json"], capture_output=True, text=True, timeout=120)
    return r, json.loads(r.stdout)["channels"][0] if r.returncode == 0 else None


def main():
    top = tempfile.mkdtemp(prefix="fragorb-qm-", dir=sys.argv[3] if len(sys.argv) > 3 else ".")
    whole = run(top, "adduct", NH3 + BH3, "pbe0")
    n, b = run(top, "nh3", NH3, "pbe0"), run(top, "bh3", BH3, "pbe0")
    r, ch = analyse(whole, n, b)
    check(ch is not None, "H3N-BH3 from NH3 and BH3 " + r.stderr[-300:])
    if ch:
        check(max(abs(m["remainder"]) for m in ch["mo"]) < 1e-6, "nothing is left over in any orbital")
        # The donor-acceptor bond puts part of an electron in the empty orbital of BH3.
        lumo = next(k for k, f in enumerate(ch["fo"]) if f["fragment"] == 1 and f["occupation"] == 0)
        got = sum(m["occupation"] * m["composition"][lumo] for m in ch["mo"])
        check(0.1 < got < 1.0, "electrons in the empty orbital of BH3: %.2f" % got)

    whole = run(top, "ethane", UP + DOWN, "pbe0")
    a, c = run(top, "up", UP, "pbe0", 2), run(top, "down", DOWN, "pbe0", 2)
    r, ch = analyse(whole, a, c)
    check(ch is not None, "ethane from two radicals, restricted open shell " + r.stderr[-300:])
    if ch:
        check(max(abs(m["remainder"]) for m in ch["mo"]) < 1e-6, "nothing is left over in any orbital")
        somo = [k for k, f in enumerate(ch["fo"]) if f["occupation"] == 1]
        got = [sum(m["occupation"] * m["composition"][k] for m in ch["mo"]) for k in somo]
        check(len(got) == 2 and abs(got[0] - got[1]) < 1e-3 and abs(got[0] - 1) < 0.1,
              "each radical's singly occupied orbital holds one electron of the bond: %s" % got)

    turned = run(top, "turned", [(s, z, y, -x) for s, x, y, z in UP], "pbe0", 2)
    r, _ = analyse(whole, turned, c)
    check(r.returncode != 0 and "symmetry off" in r.stderr, "a turned fragment is refused, with the reason")
    u = run(top, "unrestricted", UP, "upbe0", 2)
    r, _ = analyse(whole, u, c)
    check(r.returncode != 0 and "ROHF/ROKS" in r.stderr, "an unrestricted fragment of a closed shell is refused")
    return 1 if failed else 0


sys.exit(main())
