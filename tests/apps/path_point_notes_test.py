#!/usr/bin/env python3
"""Panels name the scan or IRC point their data belongs to (#1231), headless.

    tests/apps/path_point_notes_test.py --case g16irc|orcairc|scan [--build DIR] [--keep]

Three stored calculations made from the parser fixtures: a Gaussian 16 IRC
(its charges are those of the end computed last), an ORCA IRC (charges of the
TS) and a Gaussian 16 relaxed scan with orbitals at every point.  Checked: the
line on top of the Mulliken Charges, Dipole Moment, Energies and MOs panels
before and after another point is selected, and the point marked on the curve
as the one that data is of.  Exit status 77 (skip) without Xvfb, import or
the binaries.
"""
import argparse
import os
import re
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tests", "launch"))
import builder_overlay_test as bo  # noqa: E402
import harness  # noqa: E402
import irc_panel_test as ip  # noqa: E402
import orca_irc_orbitals_test as oi  # noqa: E402
import scan_panel_test as sp  # noqa: E402
from ecceqm_point_orbitals_test import (  # noqa: E402
    H2O, labels, numbers, tableDoc, tsDoc, vectorDoc)
from ecceqm_scan_panel_test import parsed  # noqa: E402
from harness import say  # noqa: E402

check = bo.check
HEAD = '<?xml version="1.0" encoding="UTF-8" standalone="yes" ?>\n'
PANELS = ("Mulliken Charges", "Dipole Moment", "Energies", "MOs")


def orcaMo():
    """MO, ORBENG and ORBOCC documents of the HCN fixture (HF, TS)."""
    run = subprocess.run([sys.executable, oi.PARSE, ".", "IRC", "Hartree Fock", "RHF", "0"],
                         input=oi.moBlock(), capture_output=True, text=True)
    rec = parsed(run.stdout)
    eng = numbers(rec["ORBENG"][0])
    n = len(eng)
    return {"ORBENG": vectorDoc("ORBENG", eng, "Hartree"),
            "ORBOCC": vectorDoc("ORBOCC", numbers(rec["ORBOCC"][0]), "electrons"),
            "MO": tableDoc("MO", n, n, numbers(rec["MO"][0]))}


def g16irc():
    coord, energy, _ = ip.logPath()
    log = open(ip.LOG).read()
    te = float(re.findall(r"SCF Done:\s+E\(\S+\)\s*=\s*(-?\d+\.\d+)", log)[-1])
    row = min(range(len(energy)), key=lambda i: abs(energy[i] - te))
    check(row in (0, len(energy) - 1) and abs(energy[row] - te) < 1e-5,
          "the log's last energy is that of an end of the path")
    docs = dict(orcaMo(),
                IRCCOORD=ip.vector("IRCCOORD", coord, "Point"),
                IRCENERGY=ip.vector("IRCENERGY", energy, "Hartree"),
                IRCGEOM=ip.tsvector(ip.logFrames()))
    return "Gaussian-16", ip.HCN, docs, te, energy, row


def orcairc():
    text = open(oi.FIXTURE).read()
    summary = text.split("IRC PATH SUMMARY")[1].split("SUGGESTED CITATIONS")[0]
    energy = [float(m) for m in re.findall(
        r"^\s+\d+\s+(-?\d+\.\d+)\s+-?\d+\.\d+\s+\d+\.\d+\s+\d+\.\d+", summary, re.M)]
    coord = [float(i - oi.TS) for i in range(len(energy))]
    te = float(re.search(r"FINAL SINGLE POINT ENERGY\s+(-?\d+\.\d+)", text).group(1))
    docs = dict(orcaMo(),
                IRCCOORD=ip.vector("IRCCOORD", coord, "Point"),
                IRCENERGY=ip.vector("IRCENERGY", energy, "Hartree"),
                IRCGEOM=ip.tsvector(ip.orcaPath()[1][7:14]))
    return "ORCA", ip.HCN, docs, te, energy, oi.TS


def scan():
    sys.path.insert(0, os.path.join(REPO, "tests", "parsers"))
    from g16_scan_orbitals_test import records, values
    rec = records()
    energy = values(rec["SCANENERGY"][-1])
    frames = [[values(r)[i:i + 3] for i in (0, 3, 6)] for r in rec["SCANGEOM"]]
    docs = {
        "SCANCOORD": sp.vector("SCANCOORD", values(rec["SCANCOORD"][-1]), "Angstrom"),
        "SCANENERGY": sp.vector("SCANENERGY", energy, "Hartree"),
        "SCANGEOM": sp.tsvector(frames),
        "ORBENG": vectorDoc("ORBENG", values(rec["ORBENG"][-1]), "Hartree"),
        "ORBOCC": vectorDoc("ORBOCC", values(rec["ORBOCC"][-1]), "electrons"),
        "MO": tableDoc("MO", 7, 7, values(rec["MO"][-1])),
        "PTORB": tsDoc("PTORB", 7, 2, "Energy Occupation",
                       [values(r) for r in rec["PTORB"]], "NA"),
        "PTMO": tsDoc("PTMO", 7, 7, labels(7, "BasFun"),
                      [values(r) for r in rec["PTMO"]], "Electrons"),
    }
    return "Gaussian-16", H2O, docs, energy[-1], energy, len(energy) - 1


def states(text):
    """Per 'pointnotes' reply: ({panel: note}, properties mark or None)."""
    out = []
    for part in text.split("BUILDER: pointnotes end")[:-1]:
        notes = dict(re.findall(r"BUILDER: pointnote (.*?) = (.*)", part))
        marks = re.findall(r"BUILDER: pathmarks selected=(-?\d+) properties=(-?\d+)", part)
        out.append((notes, int(marks[-1][1]) if marks else None))
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", default=os.path.join(REPO, "build-cmake"))
    ap.add_argument("--case", choices=("g16irc", "orcairc", "scan"), default="g16irc")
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

    code, mvm, docs, te, energy, row = globals()[args.case]()
    n = len(energy)
    other = 1  # neither an end nor the TS of the IRCs, not the scan's last
    irc = args.case != "scan"
    docs["TE"] = HEAD + '<value name="TE" units="Hartree">%.10f</value>\n' % te
    docs["MULLIKEN"] = (HEAD + '<vector name="MULLIKEN" rowLabel="Atom" rows="3" '
                        'units="e">-0.2 0.1 0.1</vector>\n')
    docs["DIPOLE"] = (HEAD + '<vector name="DIPOLE" rowLabel="Coordinate" '
                      'rowLabels="X Y Z" rows="3" units="Debye">0.1 1.2 0.0</vector>\n')

    s = harness.Session(build, "pathnote" + args.case, {}, local=True, keep=args.keep)
    png = os.path.join(s.state, "png")
    os.makedirs(png, exist_ok=True)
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
        xdisplay.SCREEN = "1500x950x24"
        display = xdisplay.Display().__enter__()
        env = s.env({"DISPLAY": display.name, "GTK_THEME": "Adwaita",
                     "PATH": wrappers + os.pathsep + s.env()["PATH"]})
        project = os.path.join(s.localData(), "users", "local", "qm")
        os.makedirs(project, exist_ok=True)
        shutil.copy(bo.PROJECT_META, os.path.join(project, ".ecce-meta"))
        calc = os.path.join(project, "calc-path-" + args.case)
        shutil.rmtree(calc, ignore_errors=True)
        shutil.copytree(ip.BASE, calc, symlinks=True)
        meta = os.path.join(calc, ".ecce-meta")
        with open(meta) as f:
            text = f.read().replace("application\t\tGaussian-16", "application\t\t" + code)
        check("application\t\t" + code in text, "the calculation is a %s one" % code)
        with open(meta, "w") as f:
            f.write(text)
        props = os.path.join(calc, "Props")
        for name in os.listdir(props):
            if name != "ESCF":
                os.unlink(os.path.join(props, name))
        with open(os.path.join(calc, "Parameters", "chemsys.mvm"), "w") as f:
            f.write(mvm)
        for name, doc in docs.items():
            with open(os.path.join(props, name), "w") as f:
                f.write(doc)

        path = "IRC Path" if irc else "Relaxed Scan"
        click = "ircclick" if irc else "scanclick"
        lines = ["wait 6000"]
        for k in (row, other):
            lines += ["list " + path, "wait 1500", "%s %d" % (click, k), "wait 1000",
                      "pointnotes"]
            for p in PANELS:
                lines += ["list " + p, "wait 1500", "pointnotes"]
        lines.append("quit")
        text, _ = bo.runScript(
            s, display, env, wrappers, ["-context", "file://" + calc + "/"],
            lines, png, "pathnote", {"ECCE_PANEL_MODE": "detail"})
        check("segmentation" not in text.lower(), "no crash in the Builder log")
        got = states(text)
        if len(got) != 2 * (1 + len(PANELS)):
            say(text[-3000:])
            check(False, "every pointnotes reply came")
            return 1
        for round_, k in enumerate((row, other)):
            block = got[round_ * (1 + len(PANELS)):][:1 + len(PANELS)]
            check(block[0][1] == row, "selected point %d: the curve marks point %d as the "
                  "one the data is of (%s)" % (k + 1, row + 1, block[0][1]))
            for p, (notes, _) in zip(PANELS, block[1:]):
                note = notes.get(p, "")
                say("point %d, %s: %s" % (k + 1, p, note))
                if p == "MOs":
                    continue
                check(note.startswith("Point %d of %d (" % (row + 1, n)),
                      "%s names point %d" % (p, row + 1))
                check(("transition state" in note) == (code == "ORCA"),
                      "%s says transition state only where it is" % p)
                check(("Selected: point %d of %d" % (other + 1, n) in note) == (k == other),
                      "%s names the selected point when it is another one" % p)
                if p == "Energies":
                    check(("%.6f Hartree" % energy[other] in note) == (k == other),
                          "Energies gives the selected point's energy")
                else:
                    check("not stored for the other points" in note,
                          "%s says the other points have none" % p)
            mo = block[-1][0].get("MOs", "")
            if args.case == "scan":
                check("scan point %d of %d" % (k + 1, n) in mo, "MOs follow the selection")
            elif args.case == "g16irc":
                check("ORCA" not in mo and "last computed point" in mo and
                      "point %d of %d" % (row + 1, n) in mo, "MOs name the end computed last")
            else:
                check("ORCA gives orbitals only at the TS" in mo if k == other else
                      "point %d of %d (transition state)" % (row + 1, n) in mo,
                      "MOs: the TS's, none elsewhere")
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()
    say("FAILED: " + "; ".join(bo.failures) if bo.failures else "PASSED")
    return 1 if bo.failures else 0


if __name__ == "__main__":
    sys.exit(main())
