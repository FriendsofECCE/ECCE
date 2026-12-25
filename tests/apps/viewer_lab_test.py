#!/usr/bin/env python3
"""The 3-D view and its panels as a student in a first lab meets them.

    tests/apps/viewer_lab_test.py [--build DIR] [--shots DIR] [--keep] [PART...]
Headless through ECCE_BUILDER_SCRIPT, one part per fault: line (a linear
molecule opens seen from its side), flat (a flat one from its face), export (folder and name an export offers),
rotation (numbers typed into Rotation X/Y/Z), units (value and unit of an
energy whole in a narrow column).

Exit status 77 (skip) without Xvfb or the built Builder.
"""
import argparse
import math
import os
import re
import shutil
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tests", "launch"))

import builder_edit_bugs_test as eb  # noqa: E402
import builder_overlay_test as bo  # noqa: E402
import harness  # noqa: E402
from harness import say  # noqa: E402

check = eb.check


def car(path, atoms):
    """A .car structure file from [(symbol, x, y, z)]."""
    with open(path, "w") as f:
        f.write("!BIOSYM archive 3\nPBC=OFF\nlab\n!DATE Mon Oct 05 "
                "12:00:00 2026\n")
        for n, (sym, x, y, z) in enumerate(atoms, 1):
            f.write("%-6s %14.9f %14.9f %14.9f XXXX 1      %-2s      %-2s"
                    "  0.000\n" % ("%s%d" % (sym, n), x, y, z, sym.lower(), sym))
        f.write("end\nend\n")
    return path


H2_Z = [("H", 0, 0, -0.37), ("H", 0, 0, 0.37)]
CO2_Z = [("C", 0, 0, 0), ("O", 0, 0, 1.16), ("O", 0, 0, -1.16)]
CO_X = [("C", -0.56, 0, 0), ("O", 0.56, 0, 0)]
N2_Y = [("N", 0, -0.55, 0), ("N", 0, 0.55, 0)]
WATER = [("O", 0, 0, 0.12), ("H", 0, 0.76, -0.47), ("H", 0, -0.76, -0.47)]
NH3 = [("N", 0, 0, 0.12), ("H", 0.94, 0, -0.27), ("H", -0.47, 0.81, -0.27),
       ("H", -0.47, -0.81, -0.27)]


def views(text):
    """(back, right) of the camera at each "camerastate"."""
    return [tuple(tuple(float(x) for x in v.split(",")) for v in m)
            for m in re.findall(
                r"BUILDER: camerastate .* back=(\S+) right=(\S+)", text)]


def same(a, b, tol=1e-3):
    return all(abs(x - y) < tol for x, y in zip(a, b))


def line(run, work):
    for name, atoms, axis, turns in (
            ("h2", H2_Z, 2, True), ("co2", CO2_Z, 2, True),
            ("n2", N2_Y, 1, True), ("co", CO_X, 0, False),
            ("nh3", NH3, None, False)):
        text = run("line-" + name, ["camerastate", "resetview", "camerastate",
                                    "shot pic" + name],
                   car(os.path.join(work, name + ".car"), atoms))
        got = views(text)
        if not check(len(got) == 2, "%s: two views (%s)" % (name, got)):
            continue
        if axis is not None:
            check(all(abs(r[axis]) > 0.98 and abs(b[axis]) < 0.2 for b, r in got),
                  "%s: seen from the side, the axis across the screen, at "
                  "opening and after Reset View (%s)" % (name, got))
        if not turns:
            check(all(same(b, (0, 0, 1)) for b, r in got),
                  "%s: the usual view is kept (%s)" % (name, got))
    h2, nh3 = (os.path.join(work, n + ".car") for n in ("h2", "nh3"))
    #  "context" opens the next structure as File > Open does; "import" would
    #  only add its atoms to the one on the screen.
    got = views(run("line-next", ["camerastate", "context " + nh3,
                                  "wait 1500", "camerastate", "context " + h2,
                                  "wait 1500", "camerastate"], h2))
    if check(len(got) == 3, "three structures one after the other (%s)" % got):
        check(same(got[1][0], (0, 0, 1)) and same(got[1][1], (1, 0, 0)),
              "the structure opened after H2 has the usual view (%s)" % got)
        check(abs(got[2][1][2]) > 0.98,
              "H2 opened again is seen from the side (%s)" % got)
    got = views(run("line-back", ["context " + h2, "wait 1500", "camerastate",
                                  "context " + nh3, "wait 1500",
                                  "camerastate"], nh3))
    check(len(got) == 2 and abs(got[0][1][2]) > 0.98 and
          same(got[1][0], (0, 0, 1)) and same(got[1][1], (1, 0, 0)),
          "back from H2 to an open structure: its usual view again (%s)" % got)
    got = views(run("line-turned", ["rotate 40", "camerastate",
                                    "context " + nh3, "wait 1500",
                                    "camerastate", "context " + h2,
                                    "wait 1500", "camerastate"], h2))
    check(len(got) == 3 and all(same(g[0], got[0][0]) and
                                same(g[1], got[0][1]) for g in got),
          "a view the user turned stays (%s)" % got)
    got = views(run("line-stored", ["sethome", "context " + h2, "wait 1500",
                                    "camerastate"], nh3))
    check(len(got) == 1 and same(got[0][0], (0, 0, 1)),
          "a home view the user stored stays (%s)" % got)


def flat(run, work):
    """Flat molecules open from the face, a stored or turned view stays."""
    #  Edge on in the usual view: the molecule lies in the xz or yz plane.
    formaldehyde = [("C", 0, 0, -0.53), ("O", 0, 0, 0.68),
                    ("H", 0.94, 0, -1.11), ("H", -0.94, 0, -1.11)]
    ring = [(math.cos(k * math.pi / 3), math.sin(k * math.pi / 3))
            for k in range(6)]
    benzene = [(sym, r * x, 0, r * z) for sym, r in (("C", 1.39), ("H", 2.48))
               for x, z in ring]
    paths = {}
    for name, atoms, normal in (("water", WATER, 0),
                                ("formaldehyde", formaldehyde, 1),
                                ("benzene", benzene, 1)):
        paths[name] = car(os.path.join(work, name + ".car"), atoms)
        got = views(run("flat-" + name, ["camerastate", "resetview",
                                         "camerastate", "shot pic" + name],
                        paths[name]))
        check(len(got) == 2 and all(abs(b[normal]) > 0.99 for b, r in got),
              "%s: seen from its face, at opening and after Reset View (%s)"
              % (name, got))
    got = views(run("flat-stored", ["sethome", "context " + paths["benzene"],
                                    "wait 1500", "camerastate"],
                    os.path.join(work, "nh3.car") if os.path.exists(
                        os.path.join(work, "nh3.car"))
                    else car(os.path.join(work, "nh3.car"), NH3)))
    check(len(got) == 1 and same(got[0][0], (0, 0, 1)),
          "flat: a home view the user stored stays (%s)" % got)
    big = [("C", 1.4 * (k % 16), 0, 1.4 * (k // 16)) for k in range(208)]
    got = views(run("flat-big", ["camerastate"],
                    car(os.path.join(work, "big.car"), big)))
    check(len(got) == 1 and same(got[0][0], (0, 0, 1)),
          "flat: a sheet of 208 atoms keeps the usual view (%s)" % got)


def calculation(run, name):
    """The arguments that open a stored calculation called name."""
    project = os.path.join(run.localData, "users", "local", "lab")
    os.makedirs(project, exist_ok=True)
    shutil.copy(bo.PROJECT_META, os.path.join(project, ".ecce-meta"))
    folder = os.path.join(project, name)
    shutil.rmtree(folder, ignore_errors=True)
    fixtures = os.path.join(HERE, "fixtures")
    shutil.copytree(os.path.join(fixtures, "calc-water-vib"), folder,
                    symlinks=True)
    shutil.copy(os.path.join(fixtures, "calc-water-freq-g16", ".ecce-meta"),
                folder)
    return ["-context", "file://" + folder + "/"]


def export(run, work):
    documents, used, config = (os.path.join(work, d)
                               for d in ("Documents", "used", "xdg"))
    for d in (documents, used, config):
        os.makedirs(d, exist_ok=True)
    with open(os.path.join(config, "user-dirs.dirs"), "w") as f:
        f.write('XDG_DOCUMENTS_DIR="%s"\n' % documents)
    text = run("export", ["wait 2000", "panel Isotope Pattern", "wait 1000",
                          "exportclick cancel Export .png",
                          "exportclick %s Export .csv" % used,
                          "exportclick cancel Export .png"],
               calculation(run, "H2_cation"),
               {"XDG_CONFIG_HOME": config, "ECCE_PANEL_MODE": "detail"})
    got = re.findall(r"EXPORT dialog folder=(.*) name=(.*)", text)
    #  The .csv button in view is that of the Spectrum panel, so two panels
    #  share the folder used last.
    want = [(documents, "H2_cation-isotope-pattern.png"),
            (documents, "H2_cation-spectrum.csv"),
            (used, "H2_cation-isotope-pattern.png")]
    check(got == want, "an export opens in the documents, then in the folder "
          "used last, named after calculation and panel (%s)" % got)


def fields(text):
    """(number, x, y, width, width needed) of X, Y, Z at each "rotationfields"."""
    got = [tuple(map(int, m)) for m in re.findall(
        r"BUILDER: rotationfield [XYZ] value=(-?\d+) at (\d+) (\d+) "
        r"width=(\d+) needs=(\d+)", text)]
    return [got[i:i + 3] for i in range(0, len(got), 3)]


def rotation(run, work):
    """Typed through X into the fields below the view."""
    if not shutil.which("xdotool"):
        say("SKIPPED rotation: xdotool is not installed")
        return
    def typed(field, number, key):
        def act(env, text):
            x, y = fields(text)[-1][field][1:3]
            for words in (["mousemove", str(x), str(y)],
                          ["click", "--repeat", "3", "1"], ["type", number],
                          ["key", key]):
                subprocess.run(["xdotool"] + words, env=env)
                time.sleep(0.4)
        return act
    for n, (key, want) in enumerate((("Return", (0, -1, 0)), ("Tab", (-1, 0, 0)),
                                     ("Return", (0, 0, 1)))):
        got = views(run("rotation-%d" % n, ["rotationfields", "shot act", "wait 500",
                                            "camerastate"],
                        acts={"act": typed(n, "90", key)}))
        check(len(got) == 1 and same(got[0][0], want, 0.02) and
              (n != 2 or abs(got[0][1][1]) > 0.99),
              "90 and %s in Rotation %s turns about %s (%s)"
              % (key, "XYZ"[n], "xyz"[n], got))
    text = run("rotation-line", ["rotationfields", "camerastate", "rotate 40",
                                 "resetview", "rotationfields", "camerastate"],
               car(os.path.join(work, "h2.car"), H2_Z))
    got = fields(text)
    if check(len(got) == 2, "the fields at opening and after Reset View (%s)" % got):
        check(all(f[3] >= f[4] for f in got[0]),
              "number and both buttons of a field fit (%s)" % got[0])
        check(all(abs(g[1][0]) == 90 for g in got),
              "the fields show the turned view of H2 at once (%s)" % got)


def units(run, work):
    text = run("units", ["framesize 1366 768", "wait 1000", "columnwidth 380",
                         "wait 1500", "shot units", "rows Energies",
                         "columnwidth 330", "wait 1500", "rows Energies"],
               calculation(run, "water"), {"ECCE_PANEL_MODE": "detail",
                                           "ECCE_OPEN_PANEL": "Energies"})
    fits = re.findall(r"BUILDER: fit (.*) \| \d+ \| (\d+) \| (\d+)", text)
    check(len(fits) >= 4 and all(int(u) <= int(w) for _, u, w in fits),
          "the unit of every energy is inside the panel (%s)" % fits)
    widths = {int(w) for _, _, w in fits}
    #  The column has a smallest width of its own, which is all a small screen gets.
    check(widths and max(widths) <= 400, "a narrow column was tried (%s)" % widths)
    labels = re.findall(r"BUILDER: selectable (.*) \| (.*) \| [01]", text)
    check(any("Hartree" in l for _, l in labels) and
          all(k[:8] in l for k, l in labels),
          "names are shortened, not lost (%s)" % labels[:3])


def software(run, work):
    """The MOs panel asks for see-through lobes before the first frame has
    told which renderer there is: drawn by the processor, the first picture
    must already be the quick one, not the sixth."""
    text = run("software", ["wait 1500", "shot software"],
               calculation(run, "water"), {"ECCE_PANEL_MODE": "detail",
                                           "ECCE_OPEN_PANEL": "MOs",
                                           "ECCE_GL_PATH": "software",
                                           "ECCE_DEBUG_TRANSPARENCY": "1"})
    frames = re.findall(r"first frame software=(\d) peeling=(\d)", text)
    check(frames and all(f == ("1", "0") for f in frames),
          "software drawing starts with quick transparency (%s)" % frames)


PARTS = {"line": line, "flat": flat, "export": export, "rotation": rotation, "units": units,
         "software": software}


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", default=os.path.join(REPO, "build-cmake"))
    ap.add_argument("--shots", help="folder for pictures")
    ap.add_argument("--keep", action="store_true")
    ap.add_argument("parts", nargs="*", metavar="PART")
    args = ap.parse_args()
    build = os.path.abspath(args.build)
    shots = os.path.abspath(args.shots) if args.shots else None
    if shots:
        os.makedirs(shots, exist_ok=True)
    if not shutil.which("Xvfb"):
        harness.skip("Xvfb is not installed")
    harness.prerequisites(build, ())
    if not os.access(os.path.join(build, "builder"), os.X_OK):
        harness.skip("builder is not built in %s" % build)
    import xdisplay

    s = harness.Session(build, "viewerlab", {}, local=True, keep=args.keep)
    for exe in bo.GUI:
        harness.link(os.path.join(build, exe), os.path.join(s.home, "bin", exe))
    wrappers = os.path.join(s.state, "wrappers")
    shutil.rmtree(wrappers, ignore_errors=True)
    shutil.copytree(os.path.join(build, "wrappers"), wrappers)
    for entry in os.listdir(wrappers):
        os.chmod(os.path.join(wrappers, entry), 0o755)
    display = None
    try:
        if not s.services(True):
            check(False, "services came up")
            return 1
        display = xdisplay.Display().__enter__()
        env = s.env({"DISPLAY": display.name, "GTK_THEME": "Adwaita",
                     "PATH": wrappers + os.pathsep + s.env()["PATH"]})

        def run(name, lines, structure=eb.STRUCTURE, extra=None,
                acts=None):
            text = eb.runBuilder(s, env, wrappers, name,
                                 ["wait 3000"] + lines + ["quit"], shots,
                                 extra=extra, structure=structure, acts=acts)
            if not check("ECCE_BUILDER_SCRIPT: quit" in text and
                         "FAIL" not in text,
                         "%s: the Builder runs to the end" % name):
                say("\n".join("      | " + l for l in text.splitlines()[-15:]))
            return text

        run.localData = s.localData()
        for part in args.parts or PARTS:
            say("== " + part)
            PARTS[part](run, s.state)
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()
    say("FAILED: " + "; ".join(eb.failures) if eb.failures else "PASSED")
    return 1 if eb.failures else 0


if __name__ == "__main__":
    sys.exit(main())
