#!/usr/bin/env python3
"""Density and orbital surfaces of small molecules are smooth at the defaults (#1557).

The General Chemistry diatomics: the Li2 and H2 total density at isovalue
0.05 au and an O2 orbital at its default isovalue, drawn with the default
grid and with a fine reference grid (ECCE_SURFACE_SPACING=0.05 A).  Scene
command "surfmesh" gives each surface's longest triangle edge, its area and
the triangles whose vertex normals point apart (drawn dark).  At the
defaults: no facet longer than 0.25 A, no such triangle, and the area within
3 % of the reference.

Same installed tree and isolation as run_tests.py (ECCE_TEST_HOME,
ECCE_TEST_WRAPPERS).  Exit 77 (skip) without an install or Xvfb.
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
#  (tag, calculation, scene lines before surfmesh)
CASES = (("li2-density", "Li2", ["mofield Density", "mopanel run", "moiso -1.30103"]),
         ("h2-density", "H2", ["mofield Density", "mopanel run", "moiso -1.30103"]),
         ("o2-orbital", "O2_paired_orbitals", ["moselect 7", "mopanel compute", "hold 2"]))
MAX_EDGE = 0.25
AREA_TOL = 0.03


def facets(out):
    """[{maxedge, area, splitnormals}] of each surface, or None."""
    path = os.path.join(out, "mesh.txt")
    if not os.path.exists(path):
        return None
    found = []
    for line in open(path):
        f = line.split()
        if f and f[0] == "facets":
            found.append(dict(zip(f[2::2], map(float, f[3::2]))))
    return found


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
    work = tempfile.mkdtemp(prefix="surface-smooth-",
                            dir=os.environ.get("ECCE_REALUSERHOME"))
    data = os.path.join(work, "data")
    os.makedirs(os.path.join(data, "users", "local"))
    os.environ["ECCE_LOCAL_DATA"] = data
    xdisplay.SCREEN = "1366x768x24"
    failures = []
    try:
        with xdisplay.Display() as display:
            subprocess.run([os.path.join(apps.INSTALL, "bin", "ecce-gateway-start")],
                           env=display.env(), timeout=180)
            for tag, calc, lines in CASES:
                url = base.makeCalc(data, calc, source=os.path.join(
                    DIATOMICS, "ecceqm-" + calc, "stored", calc))
                scene = "\n".join(lines + ["surfmesh mesh"]) + "\n"
                got = {}
                for run, env in (("default", None), ("fine", {"ECCE_SURFACE_SPACING": "0.05"})):
                    out = os.path.join(work, tag + "-" + run)
                    res = base.runBuilder(display, url, out, scene, extraEnv=env)
                    got[run] = facets(out)
                    if res.crashed or not got[run]:
                        print("FAIL  %s %s: no surface" % (tag, run))
                        print((res.log or "")[-1500:])
                        failures.append("%s %s" % (tag, run))
                if len(failures) and failures[-1].startswith(tag):
                    continue
                edge = max(s["maxedge"] for s in got["default"])
                split = sum(s["splitnormals"] for s in got["default"])
                area = sum(s["area"] for s in got["default"])
                ref = sum(s["area"] for s in got["fine"])
                for ok, what in ((edge <= MAX_EDGE, "longest facet %.3f A (at most %.2f)"
                                  % (edge, MAX_EDGE)),
                                 (split == 0, "%d triangles with normals pointing apart" % split),
                                 (ref > 0 and abs(area / ref - 1) <= AREA_TOL,
                                  "area %.3f A^2, fine grid %.3f" % (area, ref))):
                    print("%s %s: %s" % ("ok   " if ok else "FAIL ", tag, what))
                    if not ok:
                        failures.append("%s: %s" % (tag, what))
    finally:
        shutil.rmtree(work, ignore_errors=True)
    print("FAILED: " + "; ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
