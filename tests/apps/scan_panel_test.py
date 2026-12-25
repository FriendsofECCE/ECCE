#!/usr/bin/env python3
"""Relaxed Scan panel (#393), headless, with the tree's own binaries.

    tests/apps/scan_panel_test.py [--build build-cmake] [--png DIR]

The scan values are those the parser extracts from the real Gaussian output
tests/parsers/fixtures/gaussian-16/h2o2_dihedral_scan.log (read from the
parser suite's golden file).  They are written as property files of a
calculation, the Builder opens the Relaxed Scan panel, and the script command
"scancsv" exports the CSV.  The file is read back and its energies compared
with the golden values.  Exit status 77 (skip) without Xvfb, import or
binaries.
"""

import argparse
import math
import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tests", "launch"))

import builder_overlay_test as bo  # noqa: E402
import harness  # noqa: E402
from harness import say  # noqa: E402

check = bo.check
BASE = os.path.join(HERE, "fixtures", "calc-water-freq-g16")
GOLDEN = os.path.join(REPO, "tests", "parsers", "expected", "g16-h2o2-scan.txt")
HARTREE_KJ = 2625.4996
H2O2 = """title: h2o2
type: molecule
num_atoms: 4
atom_info: symbol cart
atom_list:
O 0.000000 0.730000 0.000000
O 0.000000 -0.730000 0.000000
H 0.850000 0.900000 0.300000
H -0.850000 -0.900000 0.300000
attr_list:
 0.000000   1   0   0   0
 0.000000   1   0   0   0
 0.000000   1   0   0   0
 0.000000   1   0   0   0
atom_type_list:
        8   1
        8   1
        1   1
        1   1
num_bonds: 3
bond_list:
1 2 1.00000 1
1 3 1.00000 1
2 4 1.00000 1
"""


def golden(key):
    text = open(GOLDEN).read()
    m = re.search(r"key: %s\n\s+size: (\d+)\n\s+values: ([^\n]+)" % key, text)
    return [float(v) for v in m.group(2).split()]


ALLXYZ = os.path.join(REPO, "tests", "parsers", "fixtures", "orca",
                      "h2o2_dihedral_scan.allxyz")


def allxyzFrames():
    """The 7 scan structures of the real ORCA .allxyz, read by regex."""
    frames = []
    for block in open(ALLXYZ).read().split(">"):
        rows = re.findall(r"^\s*[A-Z][a-z]?\s+(-?\d+\.\d+)\s+(-?\d+\.\d+)"
                          r"\s+(-?\d+\.\d+)\s*$", block, re.M)
        if rows:
            frames.append([[float(v) for v in r] for r in rows])
    return frames


def tsvector(frames):
    out = ['<?xml version="1.0" encoding="UTF-8" standalone="yes" ?>\n'
           '<tsvectable columnLabel="Atom" columnLabels="X Y Z" columns="3" '
           'name="SCANGEOM" rowLabel="Scan Point" rowLabels="%s" rows="%d" '
           'units="Angstrom" vectorLabel="Coordinate" vectors="1">\n'
           % (" ".join(str(i) for i in range(len(frames[0]))), len(frames[0]))]
    for i, f in enumerate(frames):
        out.append('  <step number="%d">%s</step>\n' % (
            i + 1, "   ".join("%.6f" % v for row in f for v in row)))
    out.append("</tsvectable>\n")
    return "".join(out)


def mvmCoords(path):
    """Cartesian rows of the atom_list of a chemsys.mvm."""
    text = open(path).read().split("atom_list:")[1].split("attr_list:")[0]
    return [[float(v) for v in l.split()[1:4]] for l in text.strip().splitlines()]


def metaValue(calc, key):
    for l in open(os.path.join(calc, ".ecce-meta")).read().splitlines():
        f = l.split("\t")
        if len(f) >= 4 and f[1].endswith(":" + key):
            return f[3]
    return None


GCST = ("<GeomConstraintModel>\n"
        '<Constraint type="torsion">\n  <Group>2 0 1 3</Group>\n'
        '  <Value>141.11993</Value>\n  <Scan steps="36" step="10.0"/>\n</Constraint>\n'
        '<Constraint type="bond">\n  <Group>0 1</Group>\n'
        "  <Value>1.46</Value>\n</Constraint>\n</GeomConstraintModel>\n")


def orcaGeoVibDeck(gcst):
    """The ORCA deck ai.orca writes for a GeoVib of h2o2 with this constraint file."""
    import subprocess
    import tempfile
    parsers = os.path.join(REPO, "scripts", "parsers")
    work = tempfile.mkdtemp(prefix="ecce-spc-")
    try:
        shutil.copy(os.path.join(parsers, "orca.tpl"), os.path.join(work, "t.tpl"))
        open(os.path.join(work, "w.frag"), "w").write(
            "# frag\nnum_atoms: 4\ntitle: h2o2\natom_info: symbol\natom_list:\n"
            "O 0.0 0.73 0.0\nO 0.0 -0.73 0.0\nH 0.85 0.9 0.3\nH -0.85 -0.9 0.3\n")
        open(os.path.join(work, "w.basis"), "w").write("useRouteCard 3-21G\n")
        shutil.copy(gcst, os.path.join(work, "w.con"))
        open(os.path.join(work, "w.param"), "w").write(
            "Category: SCF\nTheory: RHF\nRunType: GeoVib\nCharge: 0\n"
            "ChemSys.Multiplicity: 1\nES.Theory.UseSymmetry: 1\n")
        p = subprocess.run(["python3", os.path.join(parsers, "ai.orca"), "-p", "-f", "-b",
                            "-c", "-n", "w", "-t", "t.tpl"], cwd=work,
                           env=dict(os.environ, ECCE_HOME=REPO),
                           capture_output=True, text=True)
        return p.returncode, open(os.path.join(work, "t.tpl")).read()
    finally:
        shutil.rmtree(work, ignore_errors=True)


def vector(name, values, units):
    return ('<?xml version="1.0" encoding="UTF-8" standalone="yes" ?>\n'
            '<vector name="%s" rowLabel="Scan Point" rowLabels="%s" rows="%d" '
            'units="%s">%s</vector>\n'
            % (name, " ".join("%d-A" % (i + 1) for i in range(len(values))),
               len(values), units, "   ".join("%.5f" % v for v in values)))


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

    s = harness.Session(build, "scanpanel", {}, local=True, keep=args.keep)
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

    coord, energy = golden("SCANCOORD"), golden("SCANENERGY")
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
        calc = os.path.join(project, "calc-h2o2-scan")
        shutil.rmtree(calc, ignore_errors=True)
        shutil.copytree(BASE, calc, symlinks=True)
        with open(os.path.join(calc, "Parameters", "GeomConstraintModel.gcst"), "w") as f:
            f.write(GCST)
        props = os.path.join(calc, "Props")
        for name in os.listdir(props):
            if name != "ESCF":
                os.unlink(os.path.join(props, name))
        with open(os.path.join(calc, "Parameters", "chemsys.mvm"), "w") as f:
            f.write(H2O2)
        with open(os.path.join(props, "SCANCOORD"), "w") as f:
            f.write(vector("SCANCOORD", coord, "Degree"))
        with open(os.path.join(props, "SCANENERGY"), "w") as f:
            f.write(vector("SCANENERGY", energy, "Hartree"))
        frames = allxyzFrames()
        assert len(frames) == 7 and all(len(f) == 4 for f in frames)
        with open(os.path.join(props, "SCANGEOM"), "w") as f:
            f.write(tsvector(frames))

        kj = os.path.join(s.state, "scan-kj.csv")
        kcal = os.path.join(s.state, "scan-kcal.csv")
        lines = ["wait 6000", "background 1 1 1", "shot panel", "scancsv %s" % kj,
                 "scancsv %s kcal" % kcal, "scanclick 3", "scanclick 5",
                 "scanrow 2", "scanstep next", "scanstep last",
                 "scanstep next", "scanstep first", "scanstep prev",
                 "scanclick 4", "shot selected", "scanstatus",
                 "scancalc 3", "scanstatus", "shot created", "quit"]
        text, shots = bo.runScript(
            s, display, env, wrappers, ["-context", "file://" + calc + "/"],
            lines, png, "scanpanel",
            {"ECCE_PANEL_MODE": "detail", "ECCE_OPEN_PANEL": "Relaxed Scan"})
        check("choose the run type in the Calculation Editor" in text,
              "the status says which run type to choose for the new calculation")
        check("Vibration to see whether" in text and "Frequencies to see" not in text,
              "by the name the editor's list has")
        check("scancsv points=7 ok" in text,
              "the panel opened with 7 scan points and exported")
        check("segmentation" not in text.lower(), "no crash in the Builder log")
        if not (os.path.exists(kj) and os.path.exists(kcal)):
            say(text[-2000:])
            check(False, "both files exist")
            return 1
        say("screenshot: %s" % shots.get("panel"))

        lo = min(energy)
        for path, scale in ((kj, HARTREE_KJ), (kcal, 627.5095)):
            rows = [l.split(",") for l in open(path).read().splitlines()
                    if l and not l.startswith("#")]
            head, rows = rows[0], rows[1:]
            check(len(rows) == 7, "%s: one row per scan point" % head[3])
            # A dihedral is written from -180 to 180 in the order of the angle
            # (#508); the point number says which calculated point a row is.
            angles = [float(r[1]) for r in rows]
            check(angles == sorted(angles) and -180 <= angles[0] and angles[-1] <= 180,
                  "%s: the angles go from -180 to 180: %s" % (head[3], angles))
            check(sorted(int(r[0]) for r in rows) == list(range(1, 8)),
                  "%s: every point is there once" % head[3])
            rows.sort(key=lambda r: int(r[0]))
            check(all(abs(math.remainder(float(r[1]) - c, 360)) < 1e-4
                      for r, c in zip(rows, coord)),
                  "%s: coordinates equal the parsed ones" % head[3])
            check(all(abs(float(r[2]) - e) < 1e-6 for r, e in zip(rows, energy)),
                  "%s: absolute energies equal the parsed ones" % head[3])
            check(all(abs(float(r[3]) - (e - lo) * scale) < 1e-3
                      for r, e in zip(rows, energy)),
                  "%s: relative energies are to the lowest point" % head[3])
        check(any(l.startswith("# calculation: ")
                  for l in open(kj).read().splitlines()), "calculation named")

        # Point index 3 is frame 3 (0-based) of the structures.
        clicks = dict((m[0], m) for m in re.findall(
            r"BUILDER: scanclick (\d+) frame=(\S+) atoms: (\S+) (\S+) (\S+) "
            r"(\S+) (\S+) (\S+)", text))
        for idx in (3, 5):
            got = clicks.get(str(idx))
            check(got is not None and got[1] == str(idx),
                  "click on scan point %d shows frame %d" % (idx, idx))
            if got:
                want = frames[idx][0] + frames[idx][1]
                check(all(abs(float(a) - b) < 2e-5 for a, b in zip(got[2:], want)),
                      "scan point %d: the viewer holds the ORCA structure" % idx)
        # Table rows, playback and plot clicks move one selection, and the
        # viewer follows it.
        seq = [(m[0], int(m[1]), int(m[2]), int(m[3]), m[4:]) for m in re.findall(
            r"BUILDER: scan(?:row|step) (\S+) point=(-?\d+) row=(-?\d+) "
            r"marker=(-?\d+) atoms: (\S+) (\S+) (\S+) (\S+) (\S+) (\S+)", text)]
        check(len(seq) == 6, "scanrow and 5 scanstep commands answered (%d)" % len(seq))
        want = [("2", 2), ("next", 3), ("last", 6), ("next", 6), ("first", 0), ("prev", 0)]
        for (arg, point, row, marker, atoms), (warg, wpoint) in zip(seq, want):
            check(point == row == marker == wpoint,
                  "%s: selection, table row and plot marker agree on point %d "
                  "(got %d/%d/%d)" % (arg, wpoint, point, row, marker))
            xyz = frames[wpoint][0] + frames[wpoint][1]
            check(all(abs(float(a) - b) < 2e-5 for a, b in zip(atoms, xyz)),
                  "%s: the viewer holds the structure of point %d" % (arg, wpoint))
        check(re.search(r"scanclick 4 frame=4", text) is not None,
              "a plot click on point 4 shows frame 4")
        st = re.findall(r"BUILDER: scanstatus \[(.*)\]", text)
        check(len(st) == 2 and st[0] == "" and st[1].startswith("Created calc-h2o2-scan_point_4"),
              "status line: empty, then names the new calculation (%s)" % st)
        new = os.path.join(project, "calc-h2o2-scan_point_4")
        check("scancalc 3 url=" in text and os.path.isdir(new),
              "scancalc 3 (the 4th point, 0-based index 3) created calc-h2o2-scan_point_4")
        if os.path.isdir(new):
            for key in ("application", "theory", "runtype", "basisSetDocument"):
                check(metaValue(calc, key) is not None
                      and metaValue(new, key) == metaValue(calc, key),
                      "new calculation keeps %s (%s)" % (key, metaValue(new, key)))
            check(metaValue(new, "state") == "Created",
                  "new calculation is in the created state (%s)" % metaValue(new, "state"))
            got = mvmCoords(os.path.join(new, "Parameters", "chemsys.mvm"))
            check(len(got) == 4 and all(abs(a - b) < 1e-4 for r, f in zip(got, frames[3])
                                         for a, b in zip(r, f)),
                  "new calculation's coordinates equal SCANGEOM frame 3")
            check(not os.path.exists(os.path.join(new, "Props", "SCANGEOM")),
                  "the copy carries no results")
            gcst = os.path.join(new, "Parameters", "GeomConstraintModel.gcst")
            body = open(gcst).read() if os.path.exists(gcst) else ""
            check("<Scan" not in body and 'type="Bond"' in body
                  and 'type="Torsion"' not in body,
                  "scan point copy: the scan entry is gone, the fixed bond stays")
            check("<Scan" in open(os.path.join(
                calc, "Parameters", "GeomConstraintModel.gcst")).read(),
                  "the parent keeps its scan")
            if os.path.exists(gcst):
                rc, d = orcaGeoVibDeck(gcst)
                check(rc == 0 and "Scan" not in d and "Constraints" in d,
                      "ORCA GeoVib deck from the copy: no Scan line, the bond is a constraint")
            # constraints delete: the same code as Remove.
            text2, _ = bo.runScript(
                s, display, env, wrappers, ["-context", "file://" + new + "/"],
                ["wait 5000", "constraints show", "constraints list",
                 "constraints delete 3 1", "constraints delete 1 2",
                 "constraints delete 1 2", "constraints list", "wait 500", "quit"],
                png, "scandelete", allowUnknown=True)
            rows = re.findall(r"constraints rows=(\d+)", text2)
            check(rows == ["1", "0"],
                  "constraints delete removes the bond: rows before/after %s" % rows)
            check("constraints delete: Removed" in text2
                  and "constraints delete: No constraint is defined" in text2,
                  "delete answers ok, then FAIL for a constraint that is gone")
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()
    failures = bo.failures
    say("FAILED: " + "; ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
