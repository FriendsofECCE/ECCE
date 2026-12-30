#!/usr/bin/env python3
"""The total density starts at "Show the bonds" (#1559).

Through the MOs panel's own Compute ("mofield Density", "mopanel run"):
  - N2 and CO (General Chemistry diatomics, ECCE-QM): the starting
    isovalue ("gridfaces" iso) is 0.9 x the density at the bond midpoint,
    within TOL, with the midpoint from the nuclei "gridnuclei" reports and
    the density there from ecce-density-field --at; and it is not the old
    fixed 0.05 au.
  - O2 triplet (tests/ecceqm/fixtures/o2-roks-loc): the spin density still
    starts at its fixed 10^-2.5 au.

Same installed tree and isolation as run_tests.py (ECCE_TEST_HOME,
ECCE_TEST_WRAPPERS).  Exit 77 (skip) without an install or Xvfb.
"""
import math
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)

import apps                  # noqa: E402
import isolate               # noqa: E402
import orca_mo_test as base  # noqa: E402
import xdisplay              # noqa: E402

DIATOMICS = os.path.join(REPO, "data", "client", "examples", "genchem",
                         "molecular-orbitals-of-diatomics")
N2 = os.path.join(DIATOMICS, "ecceqm-N2", "stored", "N2")
CO = os.path.join(DIATOMICS, "ecceqm-CO", "stored", "CO")
O2 = os.path.join(REPO, "tests", "ecceqm", "fixtures", "o2-roks-loc")
TOL = 0.02
OLD_DENSITY = 0.05
SPIN_START = 10 ** -2.5


def scene(field):
    return ("mofield %s\nmopanel run\ngridfaces faces\ngridnuclei nuc\n"
            % field)


def readFaces(out):
    path = os.path.join(out, "faces.txt")
    if not os.path.exists(path):
        return None
    got = {}
    for line in open(path):
        f = line.split()
        if f:
            got[f[0]] = list(map(float, f[1:]))
    return got if "iso" in got else None


def nuclei(out):
    path = os.path.join(out, "nuc.txt")
    if not os.path.exists(path):
        return []
    rows = []
    for line in open(path):
        f = line.split()
        if len(f) == 9:
            rows.append(tuple(map(float, f[6:9])))
    return rows


def densityAt(calc, p):
    r = subprocess.run([os.path.join(apps.WRAPPERS, "ecce-density-field"),
                        calc, "--at", "%.9f,%.9f,%.9f" % p],
                       capture_output=True, text=True, timeout=300)
    rows = [l.split() for l in r.stdout.splitlines()
            if l.strip() and not l.startswith("#")]
    return float(rows[0][3]) if rows else None


def main():
    for tool in ("ecce-builder", "ecce-density-field"):
        if not os.path.exists(os.path.join(apps.WRAPPERS, tool)):
            print("SKIP: no %s under %s" % (tool, apps.WRAPPERS))
            return 77
    if not shutil.which("Xvfb"):
        print("SKIP: no Xvfb")
        return 77
    isolate.apply(apps.INSTALL)
    os.environ["ECCE_NO_REAP"] = "1"
    os.environ["GTK_THEME"] = "Adwaita"
    work = tempfile.mkdtemp(prefix="surface-bonds-",
                            dir=os.environ.get("ECCE_REALUSERHOME"))
    data = os.path.join(work, "data")
    os.makedirs(os.path.join(data, "users", "local"))
    os.environ["ECCE_LOCAL_DATA"] = data
    xdisplay.SCREEN = "1366x768x24"
    failures = []

    def check(ok, what):
        print("%s %s" % ("ok   " if ok else "FAIL ", what))
        if not ok:
            failures.append(what)

    try:
        with xdisplay.Display() as display:
            subprocess.run([os.path.join(apps.INSTALL, "bin",
                                         "ecce-gateway-start")],
                           env=display.env(), timeout=180)
            for name, source in (("n2", N2), ("co", CO)):
                url = base.makeCalc(data, name, source=source)
                calc = url[len("file://"):].rstrip("/")
                out = os.path.join(work, name)
                res = base.runBuilder(display, url, out, scene("Density"))
                got = readFaces(out)
                nuc = nuclei(out)
                if res.crashed or got is None or len(nuc) != 2:
                    check(False, "%s: density drawn, two nuclei reported"
                          % name)
                    print((res.log or "")[-1500:])
                    continue
                a, b = nuc
                bond = math.dist(a, b)
                mid = tuple(0.5 * (a[k] + b[k]) for k in range(3))
                rho = densityAt(calc, mid)
                check(rho is not None and rho > 0 and bond < 1.5,
                      "%s: bond %.3f A, density %s au at its midpoint"
                      % (name, bond, rho))
                if not rho:
                    continue
                want = 0.9 * rho
                iso = got["iso"][0]
                check(abs(iso - want) <= TOL * want,
                      "%s: density starts at %.4f au, 0.9 x the midpoint "
                      "density = %.4f (+-%.0f %%)"
                      % (name, iso, want, 100 * TOL))
                check(abs(iso - OLD_DENSITY) > TOL * OLD_DENSITY,
                      "%s: not the old fixed %.2f au" % (name, OLD_DENSITY))
            url = base.makeCalc(data, "o2", source=O2)
            out = os.path.join(work, "o2")
            res = base.runBuilder(display, url, out, scene("Spin Density"))
            got = readFaces(out)
            if res.crashed or got is None:
                print((res.log or "")[-1500:])
            iso = got["iso"][0] if got else None
            check(iso is not None and abs(iso - SPIN_START) <= 1e-3 * SPIN_START,
                  "o2: spin density starts at %s au, the fixed %.5f"
                  % ("%.5f" % iso if iso else "nothing", SPIN_START))
    finally:
        shutil.rmtree(work, ignore_errors=True)
    print("FAILED: " + "; ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
