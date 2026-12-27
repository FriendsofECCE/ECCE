#!/usr/bin/env python3
"""Molecular and solvent-accessible surface of a stored calculation (#969).

Water and benzene from the stored examples.  For each: both surfaces are
drawn with the Builder script's `molsurface` commands; area and volume must
lie within 2 % of an independent calculation (Shrake-Rupley points and a
voxel count with the same radii, probe 1.4 A; for benzene the numbers
tests/surface/molsurface_test.C holds: 244.3 A^2 and 326 A^3).  Switching to
Density and back must give the controls and the surface back, closing the
pane must remove the surface, and the saved picture must not be blank.

Same installed tree and isolation as run_tests.py.  Exit 77 (skip) without an
install, Xvfb, or numpy and PIL.
"""
import math
import os
import re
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
WATER = os.path.join(EX, "genchem", "intermolecular-interactions",
                     "ecceqm-h2o_monomer")
BENZENE = os.path.join(EX, "organic", "bonding-in-hydrocarbons", "orca-benzene")
PO_SC = os.path.join(EX, "genchem", "packing-in-solids", "qe-po_sc")
PO_A = 3.359                 # simple cubic, one atom per cell (po_sc.pwin)
BONDI = {"H": 1.2, "C": 1.7, "O": 1.52}


def ecceRadii():
    """The program's own van der Waals radii of neutral atoms, which the view uses."""
    out = {}
    for line in open(os.path.join(REPO, "data", "client", "config", "AtomicOxidationStates")):
        name, colon, rest = line.partition(":")
        if colon and name in BONDI and rest.split()[0] == "0":
            out[name] = float(rest.split()[1])
    return out


RADIUS = ecceRadii()
PROBE = 1.4
TOLERANCE = 0.02


def atoms(path):
    """Element and position of every line `El x y z` in an input file."""
    out = []
    for line in open(path):
        f = line.split()
        if len(f) == 4 and f[0] in RADIUS:
            try:
                out.append((f[0], [float(v) for v in f[1:]]))
            except ValueError:
                pass
    return out


def reference(geometry, kind, radii=RADIUS):
    """Area and volume of the surface by points and voxels, independent of the engine.

    The molecular surface is the inner envelope of the rolling probe: the
    parallel surface at one probe radius inside the accessible one, with its
    area as the change of volume with that depth."""
    import numpy
    pts = numpy.array([p for _, p in geometry])
    rad = numpy.array([radii[e] for e, _ in geometry]) + PROBE
    n = 20000 if kind == "accessible" else 4000
    i = numpy.arange(n) + 0.5
    phi = numpy.arccos(1 - 2 * i / n)
    theta = math.pi * (1 + 5 ** 0.5) * i
    unit = numpy.stack([numpy.cos(theta) * numpy.sin(phi),
                        numpy.sin(theta) * numpy.sin(phi), numpy.cos(phi)], 1)
    area, shell = 0.0, []
    for a in range(len(rad)):
        p = pts[a] + rad[a] * unit
        free = numpy.ones(n, bool)
        for b in range(len(rad)):
            if b != a:
                free &= ((p - pts[b]) ** 2).sum(1) > rad[b] ** 2
        area += 4 * math.pi * rad[a] ** 2 * free.mean()
        shell.append(p[free])
    h = 0.05 if kind == "accessible" else 0.12
    lo, hi = (pts - rad[:, None]).min() - h, (pts + rad[:, None]).max() + h
    axis = numpy.arange(lo, hi, h) + h / 2
    inside = numpy.zeros((len(axis),) * 3, bool)
    gx, gy, gz = numpy.meshgrid(axis, axis, axis, indexing="ij")
    for a in range(len(rad)):
        inside |= ((gx - pts[a][0]) ** 2 + (gy - pts[a][1]) ** 2
                   + (gz - pts[a][2]) ** 2) <= rad[a] ** 2
    if kind == "accessible":
        return area, inside.sum() * h ** 3
    grid = numpy.stack([gx[inside], gy[inside], gz[inside]], 1).astype("f4")
    shell = numpy.concatenate(shell).astype("f4")
    square = (shell ** 2).sum(1)
    depth = numpy.concatenate([
        ((g ** 2).sum(1)[:, None] + square - 2 * g @ shell.T).min(1)
        for g in numpy.array_split(grid, len(grid) // 500 + 1)])
    depth = numpy.sqrt(numpy.maximum(depth, 0))

    def volume(d):
        return (depth >= d).sum() * h ** 3
    return (volume(PROBE - 0.2) - volume(PROBE + 0.2)) / 0.4, volume(PROBE)


def states(log):
    out = []
    for m in re.finditer(r"BUILDER: molsurface (.*)", log):
        # A value may hold spaces: "kind=Molecular surface probe=1.40".
        out.append(dict(re.findall(r"(\w+)=(.*?)(?= \w+=|$)", m.group(1).strip())))
    return out


def script(png):
    lines = ["wait 5000"]
    # The view goes 20 times while its worker (slowed below) still runs.
    lines += ["molsurface show molecular", "molsurface show density"] * 20
    for kind in ("molecular", "accessible"):
        lines += ["molsurface show " + kind, "molsurface wait"]
    lines += ["saveimage %s 1 white" % png,
              "molsurface show density", "molsurface state",
              "molsurface show accessible", "molsurface wait",
              "molsurface close", "molsurface state",
              # An atom more while the worker (slowed) runs, and while the surface
              # is up: no surface or area of the structure before may stay.
              "molsurface show molecular", "add He Terminal 0 0 9", "wait 2600", "molsurface state",
              "molsurface wait", "add He Terminal 0 9 0", "wait 1000", "molsurface state",
              "molsurface wait", "quit"]
    return "\n".join(lines) + "\n"


def crystalScript():
    """Both surfaces of the solid, then a probe small enough to get between the atoms."""
    lines = []
    for kind in ("accessible", "molecular"):
        lines += ["molsurface show " + kind, "molsurface wait", "molsurface state"]
    return "\n".join(lines + ["molsurface probe 0.3", "molsurface wait", "molsurface state",
                              "quit"]) + "\n"


def run(display, data, work, name, source, text=None, panel="MOs"):
    url = base.makeCalc(data, name, source=os.path.join(source, "stored", name))
    out = os.path.join(work, name)
    os.makedirs(out, exist_ok=True)
    png = os.path.join(out, "surface.png")
    path = os.path.join(out, "script")
    open(path, "w").write(text or script(png))
    res = apps.run(display, "builder", args=("-context", url), windowTimeout=120,
                   settle=120, env={"ECCE_OPEN_PANEL": panel, "ECCE_BUILDER_SCRIPT": path,
                                    "ECCE_TEST_BACKGROUND_MS": "2000",
                                    "ECCE_TEST_DIALOG_CLOSE": "1"})
    return res, png


def blank(png):
    from PIL import Image
    import numpy
    pix = numpy.asarray(Image.open(png).convert("RGB")).reshape(-1, 3)
    return len(numpy.unique(pix, axis=0)) < 10


def main():
    if not os.path.exists(os.path.join(apps.WRAPPERS, "ecce-builder")):
        print("SKIP: no ecce-builder under %s" % apps.WRAPPERS)
        return 77
    if not shutil.which("Xvfb"):
        print("SKIP: no Xvfb")
        return 77
    try:
        import numpy, PIL  # noqa: F401,E401
    except ImportError:
        print("SKIP: numpy and PIL are needed")
        return 77
    isolate.apply(apps.INSTALL)
    os.environ["ECCE_NO_REAP"] = "1"
    os.environ["GTK_THEME"] = "Adwaita"
    work = tempfile.mkdtemp(prefix="mol-surface-", dir=os.environ.get("ECCE_REALUSERHOME"))
    data = os.path.join(work, "data")
    os.makedirs(os.path.join(data, "users", "local"))
    os.environ["ECCE_LOCAL_DATA"] = data
    xdisplay.SCREEN = "1366x768x24"
    failures = []

    def check(ok, what):
        print("%s %s" % ("ok   " if ok else "FAIL ", what))
        if not ok:
            failures.append(what)
        return ok

    try:
        with xdisplay.Display() as display:
            subprocess.run([os.path.join(apps.INSTALL, "bin", "ecce-gateway-start")],
                           env=display.env(), timeout=180)
            for name, source, inp in (
                    ("h2o_monomer", WATER, "h2o_monomer.qmin"),
                    ("benzene", BENZENE, "benzene.inp")):
                geom = atoms(os.path.join(source, inp))
                res, png = run(display, data, work, name, source)
                log = res.log or ""
                if res.crashed or not check(len(states(log)) >= 5, name + ": the script ran"):
                    print(log[-1500:])
                    failures.append(name + ": crashed or incomplete")
                    continue
                s = states(log)
                n, moved = len(geom), s[-4:]
                check(all(float(x["area"]) == 0 or int(x["atoms"]) > (n if i < 2 else int(moved[1]["atoms"]))
                          for i, x in enumerate(moved)),
                      name + ": no surface of the structure before a change")
                check(float(moved[1]["area"]) > 0 and float(moved[3]["area"]) > 0,
                      name + ": the changed structure gets its surface")
                s = s[:-4]
                seen = {(x["kind"]): x for x in s if x.get("shown") == "1" and x.get("busy") == "0"
                        and float(x.get("area", 0)) > 0}
                for kind, key in (("molecular", "Molecular surface"), ("accessible", "Solvent-accessible surface")):
                    got = seen.get(key)
                    if not check(got is not None, "%s: %s surface measured" % (name, kind)):
                        continue
                    area, vol = reference(geom, kind)
                    a, v = float(got["area"]), float(got["volume"])
                    check(abs(a - area) <= TOLERANCE * area, "%s %s: area %.1f vs %.1f A^2" % (name, kind, a, area))
                    check(abs(v - vol) <= TOLERANCE * vol, "%s %s: volume %.1f vs %.1f A^3" % (name, kind, v, vol))
                    if name == "benzene" and kind == "accessible":
                        a, v = reference(geom, kind, BONDI)
                        check(abs(a - 244.3) <= TOLERANCE * 244.3 and abs(v - 326) <= TOLERANCE * 326,
                              "the reference with Bondi's radii: engine test's 244.3 A^2 and 326 A^3")
                dens = [x for x in s if x.get("controls") == "0"]
                check(bool(dens) and dens[0]["shown"] == "0" and dens[0]["drawn"] == "0",
                      name + ": Density takes the surface and its controls away")
                back = [x for x in s[s.index(dens[0]) + 1:] if x.get("shown") == "1" and x.get("controls") == "1"] if dens else []
                check(bool(back) and float(back[-1]["area"]) > 0 and int(back[-1]["drawn"]) > 0,
                      name + ": back from Density the surface and controls are there")
                closed = s[-1]
                check(closed.get("shown") == "0" and closed.get("drawn") == "0",
                      name + ": closing the pane removes the surface")
                check(os.path.exists(png) and not blank(png), name + ": the saved picture is not blank")
            # A crystal (#1551): the surface of the solid in one cell, never a
            # sphere around its one atom.  Polonium's atoms overlap so far that
            # a 1.4 A probe cannot get in: no surface, and the solid fills the cell.
            res, _ = run(display, data, work, "po_sc", PO_SC, crystalScript(), "Surfaces")
            s = states(res.log or "")
            if res.crashed or not check(len(s) >= 3, "po_sc: the script ran"):
                print((res.log or "")[-1500:])
            else:
                cell = PO_A ** 3
                done = [x for x in s if x.get("busy") == "0" and x.get("shown") == "1"]
                pick = lambda kind, probe: ([x for x in done if x.get("kind") == kind
                                             and x.get("probe") == probe] or [{}])[-1]
                for x, kind in ((pick("Solvent-accessible surface", "1.40"), "accessible"),
                                (pick("Molecular surface", "1.40"), "molecular")):
                    check(x.get("cell") == "1" and x.get("atoms") == "1",
                          "po_sc %s: measured per cell, 1 atom in the cell (%s)" % (kind, x))
                    a, v = float(x.get("area", -1)), float(x.get("volume", -1))
                    check(0 <= a < 0.5, "po_sc %s: no surface inside the solid (area %.1f A^2)" % (kind, a))
                    check(abs(v - cell) <= TOLERANCE * cell,
                          "po_sc %s: the solid fills the cell (%.1f vs %.1f A^3)" % (kind, v, cell))
                small = pick("Molecular surface", "0.30")
                a, v = float(small.get("area", 0)), float(small.get("volume", 0))
                check(a > 0 and 0 < v < cell,
                      "po_sc probe 0.3 A: the gaps between the atoms give a surface (%.1f A^2, %.1f A^3)" % (a, v))
    finally:
        shutil.rmtree(work, ignore_errors=True)
    print("FAILED: " + "; ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
