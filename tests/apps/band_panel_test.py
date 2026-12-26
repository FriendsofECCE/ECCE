#!/usr/bin/env python3
"""Band Structure panel, headless, with the tree's own binaries.

    tests/apps/band_panel_test.py [--build build-cmake] [--png DIR]

BANDS, BANDPATH, BANDFILL and BANDGAP of silicon are written as property files
from tests/pw/ecce_golden/si-bands.epwout (the panel only draws them; the
parsing is tests/pw/ecce_results_test.py), the Builder opens the Band
Structure panel and the script commands "bandcsv" and "bandpng" export it;
the CSV must hold every energy written, the PNG must hold curves in the part of
the bands and in that of the density of states.  The same with two spins, and
with the stored aluminium, silicon and sodium chloride examples on a 1366 x 768
screen, where the plot must keep a height at which it can be read.  Exit status 77 (skip) without Xvfb,
import or binaries.
"""

import argparse
import re
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tests", "launch"))

import builder_overlay_test as bo  # noqa: E402
import harness  # noqa: E402
import irc_panel_test as irc  # noqa: E402
from harness import say  # noqa: E402

check = bo.check
GOLDEN = os.path.join(REPO, "tests", "pw", "ecce_golden", "si-bands.epwout")
EXAMPLES = os.path.join(REPO, "data", "client", "examples", "genchem", "metals-semiconductors-insulators")
DOS = os.path.join(REPO, "tests", "pw", "ecce_golden", "si-dos.epwout")


def golden():
    """(labels, path rows, energies per point, gap) from the ecce-pw output."""
    text = open(GOLDEN).read()
    part = text[text.index("\nBand structure:"):text.index("\nEnd of band structure")]
    lines = part.splitlines()
    heads, levels = [], []
    for k, line in enumerate(lines):
        if line.startswith("path "):
            heads.append(line.split())
            levels.append([float(v) for v in lines[k + 1].split()])
    gap = float(re.search(r"^  band gap +(\S+)", text, re.M)[1])
    filled = int(re.search(r"^Band structure: .*?(\d+) filled", text, re.M)[1])
    return heads, levels, gap, filled


def table(name, units, rowlabels, columns, rows, collabel):
    return ('<?xml version="1.0" encoding="UTF-8" standalone="yes" ?>\n'
            '<table columnLabel="%s" columnLabels="%s" columns="%d" name="%s" '
            'rowLabel="Path Point" rowLabels="%s" rows="%d" units="%s">%s</table>\n'
            % (collabel, " ".join(columns), len(columns), name, " ".join(rowlabels),
               len(rows), units, "\n".join("   ".join("%.8f" % v for v in r) for r in rows)))


def curves(path, columns):
    """Pixels in a curve colour (blue or red) in the given share of the width;
    frames, grid lines and text are grey."""
    out = subprocess.run(["convert", path, "-depth", "8", "ppm:-"], capture_output=True).stdout
    if not out:
        return 0
    width, height = map(int, out.split(b"\n", 2)[1].split())
    data = out[-3 * width * height:]
    first, last = (int(width * c) for c in columns)
    return sum(1 for y in range(height) for x in range(first, last)
               if max(data[3 * (y * width + x):3 * (y * width + x) + 3])
               - min(data[3 * (y * width + x):3 * (y * width + x) + 3]) > 80)


def colourRows(path, columns):
    """Rows of the pixels drawn for filled (blue) and empty (orange) states in
    the given share of the width, without the key above the plot."""
    out = subprocess.run(["convert", path, "-depth", "8", "ppm:-"], capture_output=True).stdout
    if not out:
        return [], []
    width, height = map(int, out.split(b"\n", 2)[1].split())
    data = out[-3 * width * height:]
    first, last = (int(width * c) for c in columns)
    rows = {(30, 90, 190): [], (210, 90, 30): []}
    for y in range(40, height):
        for x in range(first, last):
            at = 3 * (y * width + x)
            rows.get(tuple(data[at:at + 3]), []).append(y)
    return rows[(30, 90, 190)], rows[(210, 90, 30)]


def twoColours(path, name):
    for part, columns in (("bands", (0, 0.75)), ("density of states", (0.75, 1))):
        filled, empty = colourRows(path, columns)
        check(len(filled) > 100 and len(empty) > 100 and max(empty) <= min(filled) + 2,
              "%s, %s: blue below and orange above (%d and %d pixels)" % (name, part, len(filled), len(empty)))


def bothParts(path, what):
    left, right = curves(path, (0, 0.75)), curves(path, (0.75, 1))
    check(left > 2000 and right > 300, "%s: the picture holds bands and density of states (%d and %d pixels)"
          % (what, left, right))


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", default=os.path.join(REPO, "build-cmake"))
    ap.add_argument("--png")
    ap.add_argument("--keep", action="store_true")
    args = ap.parse_args()
    build = os.path.abspath(args.build)
    for tool in ("Xvfb", "import", "convert"):
        if not shutil.which(tool, path=os.environ.get("PATH", "") + os.pathsep + "/usr/sbin"):
            harness.skip("%s is not installed" % tool)
    harness.prerequisites(build, ())
    for exe in bo.GUI:
        if not os.access(os.path.join(build, exe), os.X_OK):
            harness.skip("%s is not built in %s" % (exe, build))
    import xdisplay

    s = harness.Session(build, "bandpanel", {}, local=True, keep=args.keep)
    png = args.png or os.path.join(s.state, "png")
    os.makedirs(png, exist_ok=True)
    for exe in bo.GUI:
        harness.link(os.path.join(build, exe), os.path.join(s.home, "bin", exe))
    wrappers = os.path.join(s.state, "wrappers")
    shutil.rmtree(wrappers, ignore_errors=True)
    shutil.copytree(os.path.join(build, "wrappers"), wrappers)
    for entry in os.listdir(wrappers):
        os.chmod(os.path.join(wrappers, entry), 0o755)
    say("binaries: %s" % os.path.realpath(os.path.join(s.home, "bin", "builder")))
    display = None
    try:
        if not s.services(True):
            check(False, "services came up")
            return 1
        xdisplay.SCREEN = "1500x950x24"
        display = xdisplay.Display().__enter__()
        env = s.env({"DISPLAY": display.name, "GTK_THEME": "Adwaita",
                     "PATH": wrappers + os.pathsep + s.env()["PATH"]})
        project = os.path.join(s.localData(), "users", "local", "qm")
        os.makedirs(project, exist_ok=True)
        shutil.copy(bo.PROJECT_META, os.path.join(project, ".ecce-meta"))
        calc = os.path.join(project, "calc-band")
        shutil.rmtree(calc, ignore_errors=True)
        shutil.copytree(irc.BASE, calc, symlinks=True)
        props = os.path.join(calc, "Props")
        for name in os.listdir(props):
            if name != "ESCF":
                os.unlink(os.path.join(props, name))
        with open(os.path.join(calc, "Parameters", "chemsys.mvm"), "w") as f:
            f.write(irc.HCN)
        heads, levels, gap, filled = golden()
        n, nb = len(heads), len(levels[0])
        labels = [h[6] if len(h) > 6 else "-" for h in heads]
        path = [[float(h[2])] + [float(v) for v in h[3:6]] for h in heads]
        for key, doc in (
                ("BANDS", table("BANDS", "eV", [h[1] for h in heads],
                                [str(b + 1) for b in range(nb)], levels, "Band")),
                ("BANDPATH", table("BANDPATH", "NA", labels, ["Distance", "K1", "K2", "K3"],
                                   path, "Component")),
                ("BANDFILL", '<value name="BANDFILL" units="NA">%d</value>\n' % filled),
                ("BANDGAP", '<value name="BANDGAP" units="eV">%s</value>\n' % gap)):
            with open(os.path.join(props, key), "w") as f:
                f.write(doc)
        # DOS of the silicon run (si-dos.epwout, a different k grid, same crystal).
        dos = [[float(v) for v in l.split()] for l in open(DOS).read().split("\nDensity of states:")[1]
               .split("End of density of states")[0].splitlines()[2:] if l.strip()]
        ndos = len(dos)
        with open(os.path.join(props, "DOS"), "w") as f:
            f.write(table("DOS", "eV", ["-"] * ndos, ["Energy", "Density", "Integral"], dos, "Component"))
        csv = os.path.join(s.state, "bands.csv")
        pngfile = os.path.join(s.state, "bands.png")
        text, shots = bo.runScript(
            s, display, env, wrappers, ["-context", "file://" + calc + "/"],
            ["wait 6000", "shot panel", "bandcsv %s" % csv, "bandpng %s" % pngfile, "quit"],
            png, "bandpanel", {"ECCE_PANEL_MODE": "detail", "ECCE_OPEN_PANEL": "Band Structure"})
        check("bandcsv points=%d bands=%d dos=%d ok" % (n, nb, ndos) in text,
              "the panel opened with %d points and %d bands and exported" % (n, nb))
        check("bandpng points=%d bands=%d dos=%d ok" % (n, nb, ndos) in text, "the plot was written as a PNG")
        bothParts(pngfile, "silicon")
        check("Indirect band gap of %.3f eV" % gap in text, "the gap is said in words")
        if os.path.exists(csv):
            rows = [l.split(",") for l in open(csv).read().splitlines() if l and l[0] != "#"][1:]
            got = [[float(v) for v in r[-nb:]] for r in rows]
            #  The zero is moved, so compare each row against the first one.
            check(len(got) == n and all(
                abs((g[b] - got[0][0]) - (levels[i][b] - levels[0][0])) < 2e-5
                for i, g in enumerate(got) for b in range(nb)),
                "the CSV holds every energy written")
        else:
            check(False, "the CSV exists")
        dcsv = os.path.join(s.state, "bands-dos.csv")
        if os.path.exists(dcsv):
            rows = [l.split(",") for l in open(dcsv).read().splitlines() if l and l[0] != "#"][1:]
            check(len(rows) == ndos and all(abs(float(r[0]) - d[0]) < 2e-5 and abs(float(r[2]) - d[1]) < 2e-6
                                            for r, d in zip(rows, dos)), "the DOS went to a second CSV, row for row")
        else:
            check(False, "the DOS file beside the CSV exists")
        say("screenshot: %s" % shots.get("panel"))

        # Two spins: spin down 0.4 eV higher and half as dense.
        extra = {
            "BANDSBETA": table("BANDSBETA", "eV", [h[1] for h in heads], [str(b + 1) for b in range(nb)],
                               [[e + 0.4 for e in row] for row in levels], "Band"),
            "BANDFILLBETA": '<value name="BANDFILLBETA" units="NA">%d</value>\n' % filled}
        for key, share in (("DOSALPHA", 2 / 3), ("DOSBETA", 1 / 3)):
            extra[key] = table(key, "eV", ["-"] * ndos, ["Energy", "Density", "Integral"],
                               [[d[0], d[1] * share, d[2] * share] for d in dos], "Component")
        for key, doc in extra.items():
            with open(os.path.join(props, key), "w") as f:
                f.write(doc)
        spin = os.path.join(png, "band-two-spins-export.png")
        text, shots = bo.runScript(
            s, display, env, wrappers, ["-context", "file://" + calc + "/"],
            ["wait 6000", "shot panel", "bandpng %s" % spin,
             "bandcsv %s" % os.path.join(s.state, "spin.csv"), "quit"],
            png, "spinpanel", {"ECCE_PANEL_MODE": "detail", "ECCE_OPEN_PANEL": "Band Structure"})
        check("Spin up (solid): Indirect band gap" in text and "Spin down (dashed): Indirect band gap" in text,
              "each spin has its words")
        bothParts(spin, "two spins")
        check(curves(spin, (0, 0.75)) > 1.3 * curves(pngfile, (0, 0.75)), "the bands of both spins are drawn")
        down = os.path.join(s.state, "spin-down.csv")
        check(os.path.exists(down) and len(open(down).read().splitlines()) > n, "spin down has a CSV of its own")
        for key in extra:
            os.unlink(os.path.join(props, key))

        # A calculation with a DOS and no bands: the panel opens on the DOS alone.
        for key in ("BANDS", "BANDPATH", "BANDFILL", "BANDGAP"):
            os.unlink(os.path.join(props, key))
        only = os.path.join(s.state, "dos-only.csv")
        text, shots = bo.runScript(
            s, display, env, wrappers, ["-context", "file://" + calc + "/"],
            ["wait 6000", "shot panel", "bandcsv %s" % only, "bandpng %s" % os.path.join(s.state, "dos.png"), "quit"],
            png, "dospanel", {"ECCE_PANEL_MODE": "detail", "ECCE_OPEN_PANEL": "Band Structure"})
        check("bandcsv points=0 bands=0 dos=%d ok" % ndos in text, "the panel opens with a density of states alone")
        check(os.path.exists(only) and len(open(only).read().splitlines()) == ndos + 2, "its CSV holds every row")
        say("screenshot: %s" % shots.get("panel"))

        # By element (#704): MgO and antiferromagnetic Fe from pw.x and projwfc.x, as qe.bands reads them.
        sys.path.insert(0, os.path.join(REPO, "tests", "parsers"))
        import qe_bands_test
        for name, parts, spins in (("mgo", ["Mg", "O"], ""), ("fe", ["Fe"], "both")):
            found = qe_bands_test.properties(os.path.join(REPO, "tests", "parsers", "fixtures", "qe", "pdos", name + ".pwout"))
            made = []
            for key in ["DOS", "DOSELEMENT"] + (["DOSALPHA", "DOSBETA", "DOSELEMENTALPHA", "DOSELEMENTBETA"] if spins else []):
                columns = ["Energy"] + (["Fe1", "Fe2"] if name == "fe" else parts) if "ELEMENT" in key else ["Energy", "Density", "Integral"]
                values = [float(v) for v in found[key][-1][0]]
                rows = [values[i:i + 3] for i in range(0, len(values), 3)]
                made.append(key)
                with open(os.path.join(props, key), "w") as f:
                    f.write(table(key, "eV", ["-"] * len(rows), columns, rows, "Component"))
            only, picture = os.path.join(s.state, name + ".csv"), os.path.join(png, "dos-element-%s.png" % name)
            text, shots = bo.runScript(
                s, display, env, wrappers, ["-context", "file://" + calc + "/"],
                ["wait 6000", "shot panel", "bandcsv %s" % only, "bandpng %s" % picture, "quit"],
                png, "element-" + name, {"ECCE_PANEL_MODE": "detail", "ECCE_OPEN_PANEL": "Band Structure"})
            check("shares of " + ", ".join(parts) in text, name + ": the panel names the elements")
            heads = open(only).read().splitlines()[1].split(",") if os.path.exists(only) else []
            check(all(p + " per eV" in heads for p in parts) and ("Fe spin down per eV" in heads) == bool(spins),
                  name + ": the CSV has a column for each (%s)" % heads)
            last = [l.split(",") for l in open(only).read().splitlines()[2:]] if heads else []
            check(len(last) == len(rows) and all(len(l) == len(heads) for l in last), name + ": and all rows of them")
            check(os.path.exists(picture) and os.path.getsize(picture) > 5000, name + ": the plot is exported")
            say("screenshots: %s %s" % (shots.get("panel"), picture))
            for key in made:
                os.unlink(os.path.join(props, key))

        # The stored examples, on a small screen.
        display.__exit__(None, None, None)
        display = None
        xdisplay.SCREEN = "1366x768x24"
        display = xdisplay.Display().__enter__()
        env["DISPLAY"] = display.name
        for name in ("aluminium", "silicon", "sodium_chloride"):
            stored = os.path.join(EXAMPLES, "eccepw-%s_bands" % name, "stored", name + "_bands")
            calc = os.path.join(project, name + "_bands")
            shutil.copytree(stored, calc)
            picture = os.path.join(png, "band-%s-export.png" % name)
            text, shots = bo.runScript(
                s, display, env, wrappers, ["-context", "file://" + calc + "/"],
                ["wait 6000", "shot panel", "bandpng %s" % picture, "bandopen", "wait 1500", "shot window", "quit"],
                png, "band-" + name, {"ECCE_PANEL_MODE": "detail", "ECCE_OPEN_PANEL": "Band Structure"})
            found = re.search(r"bandopen ok plot=(\d+)", text)
            check(found and int(found[1]) >= 240, "%s: the plot is %s pixels high at 1366 x 768"
                  % (name, found[1] if found else "?"))
            bothParts(picture, name)
            twoColours(picture, name)
            say("screenshots: %s" % sorted(shots.values()))
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()
    failures = bo.failures
    say("FAILED: " + "; ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
