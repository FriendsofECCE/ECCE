#!/usr/bin/env python3
"""Band Structure panel, headless, with the tree's own binaries.

    tests/apps/band_panel_test.py [--build build-cmake] [--png DIR]

BANDS, BANDPATH, BANDFILL and BANDGAP of silicon are written as property files
from tests/pw/ecce_golden/si-bands.epwout (the panel only draws them; the
parsing is tests/pw/ecce_results_test.py), the Builder opens the Band
Structure panel and the script commands "bandcsv" and "bandpng" export it;
the CSV must hold every energy written, the PNG must exist.  Exit status 77 (skip) without Xvfb,
import or binaries.
"""

import argparse
import re
import os
import shutil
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


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", default=os.path.join(REPO, "build-cmake"))
    ap.add_argument("--png")
    ap.add_argument("--keep", action="store_true")
    args = ap.parse_args()
    build = os.path.abspath(args.build)
    for tool in ("Xvfb", "import"):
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
        check(os.path.exists(pngfile) and os.path.getsize(pngfile) > 2000, "the PNG is not empty")
        check("Indirect band gap of %.3f eV" % gap in text, "the gap is said in words", text[-300:])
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

        # A calculation with a DOS and no bands: the panel opens on the DOS alone.
        for key in ("BANDS", "BANDPATH", "BANDFILL", "BANDGAP"):
            os.unlink(os.path.join(props, key))
        only = os.path.join(s.state, "dos-only.csv")
        text, shots = bo.runScript(
            s, display, env, wrappers, ["-context", "file://" + calc + "/"],
            ["wait 6000", "shot panel", "bandcsv %s" % only, "bandpng %s" % os.path.join(s.state, "dos.png"), "quit"],
            png, "dospanel", {"ECCE_PANEL_MODE": "detail", "ECCE_OPEN_PANEL": "Band Structure"})
        check("bandcsv points=0 bands=0 dos=%d ok" % ndos in text, "the panel opens with a density of states alone", text[-300:])
        check(os.path.exists(only) and len(open(only).read().splitlines()) == ndos + 2, "its CSV holds every row")
        say("screenshot: %s" % shots.get("panel"))
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()
    failures = bo.failures
    say("FAILED: " + "; ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
