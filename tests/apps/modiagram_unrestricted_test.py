#!/usr/bin/env python3
"""MO Diagram: an unrestricted calculation draws alpha and beta apart (#1563).

General Chemistry > Molecular orbitals of diatomics:
- O2_spins_separate (unrestricted): the calculation column has an alpha row
  (up arrows) and a beta row (down arrows) per level, each at its own
  energy; the beta pi* row lies about 5 eV above the alpha pi* row.
- O2_paired_orbitals (restricted open shell): one row per level, and pi*
  carries two up arrows.
Scene command "modiagram <name> calcrows 0".  Same installed tree and
isolation as run_tests.py; exit 77 (skip) without an install or Xvfb.
"""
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


def stored(name):
    return os.path.join(DIATOMICS, "ecceqm-" + name, "stored", name)


def rows(path):
    out = []
    if not os.path.exists(path):
        return out
    for line in open(path):
        f = line.split()
        if not f or f[0] != "calc":
            continue
        end = f.index("label") if "label" in f else len(f)
        label = " ".join(f[end + 1:])
        kv = dict(zip(f[1:end:2], f[2:end:2]))
        out.append({"eV": float(kv["eV"]), "spin": kv["spin"], "deg": int(kv["deg"]),
                    "up": float(kv["up"]), "down": float(kv["down"]), "label": label})
    return out


def main():
    if not os.path.exists(os.path.join(apps.WRAPPERS, "ecce-builder")):
        print("SKIP: no ecce-builder under %s" % apps.WRAPPERS)
        return 77
    if not shutil.which("Xvfb"):
        print("SKIP: no Xvfb")
        return 77
    isolate.apply(apps.INSTALL)
    os.environ["ECCE_NO_REAP"] = "1"
    os.environ["GTK_THEME"] = "Adwaita"
    work = tempfile.mkdtemp(prefix="modiagram-unrestricted-",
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
            subprocess.run([os.path.join(apps.INSTALL, "bin", "ecce-gateway-start")],
                           env=display.env(), timeout=180)
            got = {}
            for name in ("O2_spins_separate", "O2_paired_orbitals"):
                url = base.makeCalc(data, name, source=stored(name))
                out = os.path.join(work, name)
                base.runBuilder(display, url, out, "hold 3\nmodiagram c calcrows 0\n",
                                panel="MO Diagram")
                got[name] = rows(os.path.join(out, "c.txt"))
                for r in got[name]:
                    print("      %s: %s" % (name, r))
                check(got[name], "%s: the calculation column was drawn" % name)

            uks = got["O2_spins_separate"]
            alpha = [r for r in uks if r["spin"] == "alpha"]
            beta = [r for r in uks if r["spin"] == "beta"]
            check(alpha and len(alpha) == len(beta) and
                  not [r for r in uks if r["spin"] == "both"],
                  "unrestricted: every level as an alpha and a beta row")
            check(all(r["down"] == 0 for r in alpha) and all(r["up"] == 0 for r in beta),
                  "unrestricted: up arrows on alpha rows, down arrows on beta rows")
            #  pi*: the doubly degenerate alpha level with two alpha electrons.
            pis = [r for r in alpha if r["deg"] == 2 and r["up"] == 2]
            pi = max(pis, key=lambda r: r["eV"]) if pis else None
            partner = [r for r in beta if pi and r["label"] == pi["label"]
                       and r["deg"] == 2]
            if check(pi and partner, "unrestricted: alpha and beta pi* rows found"):
                gap = partner[0]["eV"] - pi["eV"]
                check(4.0 < gap < 7.0 and partner[0]["down"] == 0,
                      "unrestricted: beta pi* %.2f eV above alpha pi*, empty" % gap)

            roks = got["O2_paired_orbitals"]
            check(roks and all(r["spin"] == "both" for r in roks),
                  "restricted open shell: one row per level")
            check([r for r in roks if r["deg"] == 2 and r["up"] == 2 and r["down"] == 0],
                  "restricted open shell: pi* with two up arrows")
    finally:
        shutil.rmtree(work, ignore_errors=True)
    print("FAILED: " + "; ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
