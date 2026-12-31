#!/usr/bin/env python3
"""MOs panel surfaces of small molecules are smooth at the defaults (#1557).

At the default isovalue, through the panel's own Compute:
  - Li2 density (General Chemistry diatomics, ECCE-QM) at its start and
    at 0.05 au (the cores alone, the old start), and two O2 MOs
    (O2_paired_orbitals): grid spacing at most MAX_SPACING A, no triangle
    edge over MAX_EDGE A, and the per-vertex normals (from the field
    gradient) close to the facet normals: at most MAX_ROUGH of the
    area has a vertex normal more than 30 degrees off its facet, and at
    most MAX_FLIPPED is wound against its normals (drawn dark); the
    joined Li2 at its start may have MAX_ROUGH_JOINED rough at the neck.
  - benzene and a 57-atom complex (ORCA): the grid stays within
    MAX_POINTS points; the compute time is printed, not judged.
  - the two O2 MOs again on a grid of COARSE A: the starting isovalue
    (the surface enclosing 90 % of the orbital's psi^2 on the grid) agrees
    with the default grid's within ISO_AGREE, and on both grids the
    surface encloses ENCLOSED +- ENCLOSED_TOL of the integral; with the
    Start at list on "0.05 au" ("mopreset 0.05") both grids start at 0.05.

Scene commands: "gridfaces" (points per axis, box, compute ms) and
"exportiso" (the drawn triangles with their normals).  --shot DIR saves
each small-molecule case on a white background.

Same installed tree and isolation as run_tests.py (ECCE_TEST_HOME,
ECCE_TEST_WRAPPERS).  Exit 77 (skip) without an install or Xvfb.
"""
import argparse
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

EX = os.path.join(REPO, "data", "client", "examples")
DIATOMICS = os.path.join(EX, "genchem", "molecular-orbitals-of-diatomics")
LI2 = os.path.join(DIATOMICS, "ecceqm-Li2", "stored", "Li2")
O2 = os.path.join(DIATOMICS, "ecceqm-O2_paired_orbitals", "stored",
                  "O2_paired_orbitals")
BENZENE = os.path.join(EX, "getting-started", "orca-benzene", "stored",
                       "benzene")
COMPLEX = os.path.join(EX, "spectroscopy", "sulfate-coordination",
                       "orca-co2_en4_oh_so4_bridged", "stored",
                       "co2_en4_oh_so4_bridged")
MAX_SPACING = 0.15
MAX_EDGE = 0.30
MAX_ROUGH = 0.02
#  The density starts just below the Li-Li midpoint density, so the two
#  atoms are joined by a narrow neck whose curvature radius nears the
#  0.17 A facets: there the facets, not the gradient normals, are off.
MAX_ROUGH_JOINED = 0.05
MAX_FLIPPED = 0.001
MAX_POINTS = 2.2e6
COARSE = 0.2
ISO_AGREE = 0.05
ENCLOSED = 0.90
ENCLOSED_TOL = 0.02

#  (name, calculation, field, MO number or 0, judged, env, iso): judged is
#  False, True (MAX_ROUGH) or that case's rough limit; iso is a log10
#  isovalue the slider is moved to after Compute.  ECCE_SURFACE_PROPS=1
#  times the older per-atom walk, which calculations without results.h5
#  and localised orbitals still use.
CASES = (("li2-rho", LI2, "Density", 0, MAX_ROUGH_JOINED, None, None),
         ("li2-rho-005", LI2, "Density", 0, True, None, math.log10(0.05)),
         ("o2-mo5", O2, "MO", 5, True, None, None),
         ("o2-mo8", O2, "MO", 8, True, None, None),
         ("benzene-rho", BENZENE, "Density", 0, False, None, None),
         ("benzene-rho-walk", BENZENE, "Density", 0, False,
          {"ECCE_SURFACE_PROPS": "1"}, None),
         ("co2-57-rho", COMPLEX, "Density", 0, False, None, None))


def scene(field, mo, shot, spacing=None, preset=None, iso=None):
    lines = ["mofield " + field]
    if spacing:
        lines.append("mogridspacing %g" % spacing)
    if preset:
        lines.append("mopreset " + preset)
    if mo:
        lines.append("moselect %d" % mo)
    lines.append("mopanel run")
    if iso is not None:
        lines.append("moiso %g" % iso)
    lines += ["gridfaces faces", "exportiso lobes"]
    if shot:
        lines.append("background 1 1 1")
    return "\n".join(lines) + "\n"


def readFaces(out):
    path = os.path.join(out, "faces.txt")
    if not os.path.exists(path):
        return None
    got = {}
    for line in open(path):
        f = line.split()
        if f:
            got[f[0]] = list(map(float, f[1:]))
    return got if {"edge", "dim"} <= set(got) else None


def sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def unit(v):
    n = math.sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2])
    return (v[0] / n, v[1] / n, v[2] / n) if n > 0 else None


def dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def triangles(out):
    """Facet measures over every exported lobe, or None without triangles.

    "rough" and "flipped" are fractions of the surface area, so the slivers
    marching cubes leaves (tiny triangles with an ill-defined facet normal)
    do not count for more than they show."""
    path = os.path.join(out, "lobes-iso.txt")
    if not os.path.exists(path):
        return None
    tris = 0
    edge = area = rough = flipped = 0.0
    for line in open(path):
        f = line.split()
        if not f or f[0] != "tri":
            continue
        v = list(map(float, f[1:]))
        p = [v[6 * i:6 * i + 3] for i in range(3)]
        n = [unit(v[6 * i + 3:6 * i + 6]) for i in range(3)]
        for i in range(3):
            e = sub(p[i], p[(i + 1) % 3])
            edge = max(edge, math.sqrt(dot(e, e)))
        c = cross(sub(p[1], p[0]), sub(p[2], p[0]))
        a = 0.5 * math.sqrt(dot(c, c))
        face = unit(c)
        tris += 1
        if face is None or None in n:
            continue
        area += a
        mean = unit(tuple(sum(k) for k in zip(*n)))
        if mean is None or dot(face, mean) < 0.0:
            flipped += a
        elif min(dot(face, k) for k in n) < math.cos(math.radians(30.0)):
            rough += a
    if area == 0.0:
        return None
    return {"tris": tris, "edge": edge, "area": area, "rough": rough / area,
            "flipped": flipped / area}


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2],
            a[0] * b[1] - a[1] * b[0])


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--shot", help="save PNGs here")
    opts = ap.parse_args()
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
    isos = {}
    try:
        with xdisplay.Display() as display:
            subprocess.run([os.path.join(apps.INSTALL, "bin",
                                         "ecce-gateway-start")],
                           env=display.env(), timeout=180)
            for name, source, field, mo, judged, env, iso in CASES:
                url = base.makeCalc(data, name, source=source)
                shot = None
                if opts.shot and judged:
                    os.makedirs(opts.shot, exist_ok=True)
                    shot = os.path.join(opts.shot, name + ".png")
                out = os.path.join(work, name)
                res = base.runBuilder(display, url, out,
                                      scene(field, mo, shot, iso=iso), shot=shot,
                                      extraEnv=env)
                got = readFaces(out)
                tri = triangles(out)
                if res.crashed or got is None or tri is None:
                    print("FAIL  %s: no result" % name)
                    failures.append(name)
                    print((res.log or "")[-1500:])
                    continue
                dim = [int(d) for d in got["dim"]]
                spacing = max(e / (d - 1) for e, d in zip(got["edge"], dim))
                points = dim[0] * dim[1] * dim[2]
                why = []
                if judged:
                    if spacing > MAX_SPACING:
                        why.append("spacing")
                    if tri["edge"] > MAX_EDGE:
                        why.append("facet size")
                    limit = MAX_ROUGH if judged is True else judged
                    if tri["rough"] > limit:
                        why.append("normals off the facets")
                    if tri["flipped"] > MAX_FLIPPED:
                        why.append("triangles wound against their normals")
                if points > MAX_POINTS:
                    why.append("too many points")
                print("%s %s: grid %s (%.3f A, %d points) in %.0f ms; %d "
                      "triangles, %.2f A2, longest edge %.3f A, %.2f%% rough, "
                      "%.3f%% flipped%s" % (
                          "FAIL " if why else "ok   ", name,
                          "x".join(map(str, dim)), spacing, points,
                          got.get("ms", [0])[0], tri["tris"], tri["area"],
                          tri["edge"],
                          100 * tri["rough"], 100 * tri["flipped"],
                          (": " + ", ".join(why)) if why else ""))
                if why:
                    failures.append(name)
                if field == "MO":
                    isos[name] = got
            for name, source, field, mo, judged, env, iso in CASES:
                if field != "MO":
                    continue
                cname = name + "-coarse"
                url = base.makeCalc(data, cname, source=source)
                out = os.path.join(work, cname)
                res = base.runBuilder(display, url, out,
                                      scene(field, mo, None, COARSE))
                got = readFaces(out)
                fine = isos.get(name)
                if res.crashed or got is None or fine is None or \
                        "enclosed" not in got or "enclosed" not in fine:
                    print("FAIL  %s: no result" % cname)
                    failures.append(cname)
                    print((res.log or "")[-1500:])
                    continue
                spacing = max(e / (d - 1) for e, d in
                              zip(got["edge"], got["dim"]))
                a, b = fine["iso"][0], got["iso"][0]
                why = []
                if abs(b - a) > ISO_AGREE * a:
                    why.append("starting isovalue depends on the grid")
                for grid, g in (("default", fine), ("coarse", got)):
                    if abs(g["enclosed"][0] - ENCLOSED) > ENCLOSED_TOL:
                        why.append("%s grid encloses %.3f" %
                                   (grid, g["enclosed"][0]))
                print("%s %s: starting isovalue %.4f (default grid) vs "
                      "%.4f (%.3f A), %+.1f%%; encloses %.3f / %.3f of "
                      "psi^2 in the box (box holds %.3f / %.3f)%s" % (
                          "FAIL " if why else "ok   ", name, a, b, spacing,
                          100 * (b - a) / a, fine["enclosed"][0],
                          got["enclosed"][0], fine["norm"][0],
                          got["norm"][0],
                          (": " + ", ".join(why)) if why else ""))
                if why:
                    failures.append(cname)
                #  The 0.05 au preset, chosen before the orbital is drawn,
                #  gives 0.05 on both grids.
                for spacing in (None, COARSE):
                    pname = "%s-005%s" % (name, "-coarse" if spacing else "")
                    url = base.makeCalc(data, pname, source=source)
                    out = os.path.join(work, pname)
                    res = base.runBuilder(display, url, out,
                                          scene(field, mo, None, spacing,
                                                "0.05"))
                    got = readFaces(out)
                    ok = got is not None and not res.crashed and \
                        abs(got["iso"][0] - 0.05) < 1e-6
                    print("%s %s: 0.05 au preset gives %s" % (
                        "ok   " if ok else "FAIL ", pname,
                        "%.4f" % got["iso"][0] if got else "no result"))
                    if not ok:
                        failures.append(pname)
                        print((res.log or "")[-1500:])
    finally:
        shutil.rmtree(work, ignore_errors=True)
    print("FAILED: " + "; ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
