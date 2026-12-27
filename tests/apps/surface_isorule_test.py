#!/usr/bin/env python3
"""Surfaces: the starting isovalue is chosen from the grid (#1559).

General Chemistry diatomics (ECCE-QM):
- Li2 density with "Show the bonds" is one piece; He2 (3.0 A, no bond
  drawn) stays two pieces.
- Li2 2s-sigma (MO 3) and N2 3sigma_g (MO 7) start at the value enclosing
  90 % of |psi|^2; that value drawn on a finer grid (0.09 A instead of
  0.12 A, ECCE_SURFACE_SPACING; finer passes the million-point budget)
  still encloses 0.90 +- 0.01.
- A value set with the slider is kept when another orbital is chosen.

Same installed tree and isolation as run_tests.py.  Exit 77 (skip) without
an install or Xvfb.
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


def stored(name):
    return os.path.join(DIATOMICS, "ecceqm-" + name, "stored", name)


def readState(out, name):
    path = os.path.join(out, name + ".txt")
    if not os.path.exists(path):
        return {}
    state = {}
    for line in open(path):
        key, _, value = line.rstrip("\n").partition(" ")
        state[key] = value
    return state


def pieces(out):
    path = os.path.join(out, "mesh.txt")
    if not os.path.exists(path):
        return None
    for line in open(path):
        if line.startswith("pieces "):
            return int(line.split()[1])
    return None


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
    work = tempfile.mkdtemp(prefix="surface-isorule-",
                            dir=os.environ.get("ECCE_REALUSERHOME"))
    data = os.path.join(work, "data")
    os.makedirs(os.path.join(data, "users", "local"))
    os.environ["ECCE_LOCAL_DATA"] = data
    xdisplay.SCREEN = "1366x768x24"
    failures = []

    def check(ok, what):
        print(("ok    " if ok else "FAIL  ") + what)
        if not ok:
            failures.append(what)

    def run(display, url, tag, lines, env=None):
        out = os.path.join(work, tag)
        res = base.runBuilder(display, url, out, "\n".join(lines) + "\n",
                              extraEnv=env)
        if res.crashed:
            print((res.log or "")[-1500:])
        return out

    try:
        with xdisplay.Display() as display:
            subprocess.run([os.path.join(apps.INSTALL, "bin",
                                         "ecce-gateway-start")],
                           env=display.env(), timeout=180)
            li2 = base.makeCalc(data, "Li2", source=stored("Li2"))
            he2 = base.makeCalc(data, "He2", source=stored("He2"))
            n2 = base.makeCalc(data, "N2", source=stored("N2"))

            density = ["mofield Density", "morule bonds", "mopanel run",
                       "mosurf state", "surfmesh mesh"]
            out = run(display, li2, "li2-bonds", density)
            st = readState(out, "state")
            print("Li2 density: %s" % st.get("iso_note"))
            check(st.get("iso_rule") == "bonds", "Li2: the bond rule chose the value")
            check(pieces(out) == 1, "Li2: the density surface is one piece "
                  "(got %s)" % pieces(out))
            out = run(display, he2, "he2-bonds", density)
            st = readState(out, "state")
            print("He2 density: %s" % st.get("iso_note"))
            check(st.get("iso_rule") == "nobonds", "He2: no bond, 95 % rule")
            check(pieces(out) == 2, "He2: two pieces (got %s)" % pieces(out))

            for name, url, mo in (("Li2", li2, 3), ("N2", n2, 7)):
                out = run(display, url, name + "-mo",
                          ["moclick %d" % mo, "mowait done", "mosurf state"])
                st = readState(out, "state")
                print("%s MO %d: %s" % (name, mo, st.get("iso_note")))
                check(st.get("iso_rule") == "enclose90",
                      "%s MO %d: the 90 %% rule chose the value" % (name, mo))
                try:
                    iso = float(st.get("iso_value", "0"))
                except ValueError:
                    iso = 0.0
                if iso <= 0:
                    check(False, "%s MO %d: an isovalue" % (name, mo))
                    continue
                out = run(display, url, name + "-mo-fine",
                          ["moclick %d" % mo, "mowait done",
                           "moiso %.6f" % math.log10(iso), "mosurf state"],
                          env={"ECCE_SURFACE_SPACING": "0.09"})
                st = readState(out, "state")
                frac = float(st.get("iso_enclosed", "-1"))
                print("%s MO %d: %.4g au encloses %.4f on the finer grid"
                      % (name, mo, iso, frac))
                check(abs(frac - 0.90) <= 0.01,
                      "%s MO %d: 0.90 +- 0.01 on a finer grid" % (name, mo))

            out = run(display, li2, "li2-typed",
                      ["moclick 3", "mowait done", "moiso -1.5",
                       "moclick 2", "mowait done", "mosurf state"])
            st = readState(out, "state")
            check(st.get("iso_rule") == "typed" and
                  abs(float(st.get("iso_value", "0")) - 10 ** -1.5) < 1e-4,
                  "a value set by hand stays for the next orbital (%s, %s)"
                  % (st.get("iso_rule"), st.get("iso_value")))
    finally:
        shutil.rmtree(work, ignore_errors=True)
    print("FAILED: " + "; ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
