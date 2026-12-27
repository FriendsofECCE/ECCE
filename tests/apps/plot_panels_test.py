#!/usr/bin/env python3
"""Every property panel with a plot, at 1366 x 768: the plot can be read.

    tests/apps/plot_panels_test.py [--build build-cmake] [--png DIR] [--only WORD] [--table FILE]

Opens every entry of the Properties list for a set of stored examples and
prepared calculations in the list + detail layout and asks the script command
"plotheights" for the plots shown.  The first plot of each panel must be at
least LEAST pixels high and seen without scrolling, the others at least LOW.
New panels are covered as soon as one of the calculations offers them; PANELS
names those that must have been met.  Exit status 77 (skip) without Xvfb,
import or binaries.
"""

import argparse
import os
import re
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
for folder in (HERE, os.path.join(REPO, "tests", "launch"), os.path.join(REPO, "tests", "plots")):
    sys.path.insert(0, folder)

import builder_overlay_test as bo  # noqa: E402
import harness  # noqa: E402
import irc_panel_test as irc  # noqa: E402
import makecalc  # noqa: E402
import pull_panel_test as pull  # noqa: E402
import scf_process_test as scf  # noqa: E402
from harness import say  # noqa: E402

check = bo.check
EXAMPLES = os.path.join(REPO, "data", "client", "examples")
NWCHEM = os.path.join(REPO, "tests", "parsers", "fixtures", "nwchem")
LEAST = 200
LOW = 120

STORED = (
    "genchem/metals-semiconductors-insulators/eccepw-silicon_bands/stored/silicon_bands",
    "genchem/gases-liquids-solids/eccemd-argon_gas/stored/argon_gas",
    "workflows/sn2-cl-ch3br/g16-scan/stored/sn2_scan",
    "workflows/sn2-cl-ch3br/g16-irc/stored/sn2_irc",
    "workflows/sn2-cl-ch3br/g16-qst3/stored/sn2_qst3",
    "workflows/aminopyridine-protonation/crest-ap_protonation/stored/ap_protonation",
    "genchem/diffraction/qe-nacl_powder/stored/nacl_powder",
    "test/mo-table-check/orca-formaldehyde/stored/formaldehyde",
    "spectroscopy/excited-states/ecceqm-formaldehyde_excited/stored/formaldehyde_excited",
)

#  The calculations the QST3 example refers to: Reaction Energies draws its
#  profile only when both can be read.
PICKS = (("QSTReactant", "workflows/sn2-cl-ch3br/g16-reactant/stored/sn2_reactant"),
         ("QSTProduct", "workflows/sn2-cl-ch3br/g16-product/stored/sn2_product"))

#  Panels that draw a plot, by what must have been measured.
PANELS = (
    "Isotope Pattern", "Band Structure", "Diffraction", "Speed Distribution", "Displacement (MSD)",
    "MD Analysis", "NWChem MD Plots", "Relaxed Scan", "IRC Path", "Reaction Energies",
    "Protonation Sites", "Geometry Trace", "Geometry Step Plots", "Wave Step Plots", "SCF Process",
    "MO Diagram", "Density Map", "Density Profile", "Density of States (OPDOS)",
    "Vibrational Frequencies", "UV/Vis Spectrum", "NMR spectrum", "Pull Force",
    "Stress against Strain", "Reaction Trace", "Equilibrium Constant Plot",
    "Forward Rate Constant Plot--TST", "Forward Rate Constant Plot--TST and CVT",
    "Forward Rate Constant Plot--TST/CVT Ratio", "1D Metadynamics Potential",
)

#  Panels the Properties menu only offers, made when chosen (#1552): not in
#  the list, so opened by name on a calculation with a structure.
OFFERED = {"Isotope Pattern": "formaldehyde"}


def put(calc, key, text):
    with open(os.path.join(calc, "Props", key), "w") as f:
        f.write(text)


def prepared(work):
    """Calculations for the panels no stored example has: [folder, ...]."""
    rates = os.path.join(work, "prepared_rates")
    makecalc.make_synthetic(rates)
    steps = os.path.join(work, "prepared_steps")
    makecalc.make("g16-h2o-optfreq", steps)
    #  That base calculation holds its metadata for a WebDAV server only; a
    #  local folder without .ecce-meta is no calculation and offers no panels.
    for calc in (rates, steps):
        shutil.copy(os.path.join(irc.BASE, ".ecce-meta"), calc)
        shutil.copy(os.path.join(irc.BASE, "Parameters", ".ecce-meta"), os.path.join(calc, "Parameters"))

    calc = os.path.join(work, "prepared_rest")
    shutil.copytree(irc.BASE, calc, symlinks=True)
    head = '<?xml version="1.0" encoding="UTF-8" standalone="yes" ?>\n'
    put(calc, "ISOSHIELD", head + '<vector name="ISOSHIELD" rowLabel="Atom" rows="3" '
        'units="PPM">320.1   31.2   31.2</vector>\n')
    for key, vals, units in (("PULLTIME", pull.TIME, "ps"), ("PULLDIST", pull.DIST, "nm"),
                             ("PULLFORCE", pull.FORCE, "kJ/mol/nm")):
        put(calc, key, pull.vector(key, vals, units))
    strain = [0.5 * i for i in range(12)]
    put(calc, "STRESSSTRAIN", scf.table("STRESSSTRAIN", "GPa", ["%g" % e for e in strain], ["Stress"],
                                        [[0.4 * e] for e in strain], "Quantity"))
    out = subprocess.run([sys.executable, os.path.join(REPO, "scripts", "parsers", "ecceqm.parse")],
                         input=open(scf.TRACE).read(), capture_output=True, text=True, check=True).stdout
    for key in ("SCFSTEPS", "SCFLEVELS", "SCFLEVELOCC"):
        put(calc, key, scf.document(out, key))
    put(calc, "TEMDVEC", pull.vector("TEMDVEC", [1.0, 2.0], "kJoule/Mole"))
    os.makedirs(os.path.join(calc, "Outputs"), exist_ok=True)
    for name in ("md_dynamics.prp", "md_pmf-001.pmf", "md_pmf-002.pmf"):
        shutil.copy(os.path.join(NWCHEM, name), os.path.join(calc, "Outputs"))
    return [rates, steps, calc]


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", default=os.path.join(REPO, "build-cmake"))
    ap.add_argument("--png")
    ap.add_argument("--only", help="only calculations or panels with this word")
    ap.add_argument("--table", help="write the measured heights there, tab separated")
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

    s = harness.Session(build, "plotpanels", {}, local=True)
    png = args.png or os.path.join(s.state, "png")
    os.makedirs(png, exist_ok=True)
    for exe in bo.GUI:
        harness.link(os.path.join(build, exe), os.path.join(s.home, "bin", exe))
    #  Diffraction computes its pattern with the program's own tool.
    xrd = os.path.join(s.home, "bin", "ecce-xrd")
    shutil.copy(os.path.join(REPO, "scripts", "ecce_xrd.py"), xrd)
    os.chmod(xrd, 0o755)
    wrappers = os.path.join(s.state, "wrappers")
    shutil.rmtree(wrappers, ignore_errors=True)
    shutil.copytree(os.path.join(build, "wrappers"), wrappers)
    for entry in os.listdir(wrappers):
        os.chmod(os.path.join(wrappers, entry), 0o755)
    display = None
    met = {}      # panel -> [(height, seen, width, pane width, pane height), ...]
    try:
        if not s.services(True):
            check(False, "services came up")
            return 1
        xdisplay.SCREEN = "1366x768x24"
        display = xdisplay.Display().__enter__()
        env = s.env({"DISPLAY": display.name, "GTK_THEME": "Adwaita",
                     "PATH": wrappers + os.pathsep + s.env()["PATH"]})
        packs = os.path.join(build, "test-packs")
        if os.path.isdir(packs):
            env["ECCE_PACK_DIRS"] = packs
        project = os.path.join(s.localData(), "users", "local", "qm")
        os.makedirs(project, exist_ok=True)
        shutil.copy(bo.PROJECT_META, os.path.join(project, ".ecce-meta"))
        calcs = prepared(project)
        for path in STORED:
            calcs.append(os.path.join(project, os.path.basename(path)))
            shutil.copytree(os.path.join(EXAMPLES, path), calcs[-1])
        with open(os.path.join(project, "sn2_qst3", "Parameters", "SetupParams"), "a") as f:
            for key, path in PICKS:
                pick = os.path.join(project, os.path.basename(path))
                shutil.copytree(os.path.join(EXAMPLES, path), pick)
                f.write("ES.Runtype.GeomOpt.%s|file://%s||1|1|menu_input\n" % (key, pick))
        for calc in calcs:
            name = os.path.basename(calc)
            argv = ["-context", "file://" + calc + "/"]
            mode = {"ECCE_PANEL_MODE": "detail"}
            text, _ = bo.runScript(s, display, env, wrappers, argv, ["wait 5000", "plist", "quit"],
                                   png, name + "-list", mode)
            entries = [l.split("/", 1)[1].strip() for l in text.splitlines()
                       if l.startswith("BUILDER: entry ") and "/" in l]
            check(entries, "%s: the Properties list has entries" % name)
            entries += [p for p, on in OFFERED.items() if on == name and p not in entries]
            entries = [e for e in entries if e not in met and
                       (not args.only or args.only in e or args.only in name)]
            if not entries:
                continue
            lines = ["wait 5000"]
            for n, entry in enumerate(entries):
                lines += ["panel " + entry, "wait 2500", "plotheights", "shot p%d" % n]
            text, shots = bo.runScript(s, display, env, wrappers, argv, lines + ["quit"], png, name, mode)
            for n, entry in enumerate(entries):
                found = re.findall(r"plotheight (\d+) seen (\d+) width (\d+) pane (\d+)x(\d+) in %s$"
                                   % re.escape(entry), text, re.M)
                shot = shots.get("p%d" % n)
                if found:
                    met[entry] = [tuple(int(v) for v in f) for f in found]
                    if shot:
                        os.replace(shot, os.path.join(png, "plot-%s.png" % re.sub(r"\W+", "-", entry).strip("-")))
                elif shot:
                    os.unlink(shot)
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()
    for entry, plots in sorted(met.items()):
        first = plots[0]
        check(first[0] >= LEAST and first[1] >= LEAST and all(p[0] >= LOW for p in plots),
              "%s: %s pixels high, %d of the first seen, in a pane of %d x %d"
              % (entry, " and ".join(str(p[0]) for p in plots), first[1], first[3], first[4]))
    if args.table:
        with open(args.table, "w") as f:
            for entry, plots in sorted(met.items()):
                f.write("%s\t%s\t%d\t%dx%d\n" % ((entry, "+".join(str(p[0]) for p in plots)) + (
                    plots[0][1], plots[0][3], plots[0][4])))
    if not args.only:
        for panel in PANELS:
            check(panel in met, "%s was opened with a plot" % panel)
    failures = bo.failures
    say("FAILED: " + "; ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
