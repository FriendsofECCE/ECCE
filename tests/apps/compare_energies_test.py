#!/usr/bin/env python3
"""
Tools > Compare Energies in the Organizer (#573), headless.

Three local-data calculations made from fixtures/calc-water-opt (final
energy -76.0107465054306 Hartree): A as it is; B with another energy and
another code; C without a final energy.  The ECCE_TEST_ORGANIZER hook
"compareenergies <sideA> <sideB>" prints what the dialog shows (a side is
"[-][N*]url,..." : calculations with a sign and a coefficient) and
"comparedialog <sideA> <sideB> <png>" opens the dialog itself:

- A against B: the E row with both sums in hartree to 6 decimals, B - A to
  1 decimal in kJ/mol and kcal/mol and 2 in eV, rows that need frequencies,
  and the warning that the code differs;
- A against 2*B: the coefficient is applied, and the atoms differ;
- A against C: no table, the note that C has no final energy;
- A against the same calculation with density fitting (#1472): the method
  differs; fitted against fitted does not warn;
- functional and dispersion as Gaussian and NWChem store them: either one
  differing warns, greyed-out settings are not compared;
- Head-Gordon: the S row is ecce-thermo's delta S for that treatment;
- a species with an imaginary frequency is named in a warning;
- the dialog shows the same table and notes in its two areas, and its Copy
  text keeps full precision.

ECCE_COMPARE_PNGS=<dir> keeps the capture of the dialog there.  Same
installed tree and isolation as run_tests.py.  Exit 77 (skip) without an
install or Xvfb.
"""

import math
import os
import re
import shutil
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import json        # noqa: E402
import subprocess  # noqa: E402

import apps       # noqa: E402
import fixture    # noqa: E402
import run_tests  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(HERE))
PROJECT_META = os.path.join(ROOT, "tools", "screenshots", "data",
                            "project.ecce-meta")
NS = "http://www.emsl.pnl.gov/ecce:"
E_A = -76.0107465054306
E_B = -75.5
KJ, KCAL, EV = 2625.4996394799, 2625.4996394799 / 4.184, 27.211386245988

failures = []


def check(ok, what, detail=""):
    print("%s %s%s" % ("ok   " if ok else "FAIL ", what,
                       ("\n      " + detail) if (detail and not ok) else ""))
    if not ok:
        failures.append(what)
    return ok


def makeCalc(project, name, energy, code):
    calc = os.path.join(project, name)
    shutil.copytree(os.path.join(fixture.FIXTURES, "calc-water-opt"), calc,
                    symlinks=True)
    te = os.path.join(calc, "Props", "TE")
    if energy is None:
        os.remove(te)
    else:
        text = open(te).read().replace("-7.60107465054306e+01", "%.14e" % energy)
        open(te, "w").write(text)
    meta = os.path.join(calc, ".ecce-meta")
    lines = []
    for line in open(meta).read().splitlines():
        if line.startswith(".\t" + NS + "application\t"):
            line = ".\t%sapplication\t\t%s" % (NS, code)
        lines.append(line)
    open(meta, "w").write("\n".join(lines) + "\n")
    return calc


def makeFitted(project, name):
    calc = makeCalc(project, name, E_A - 8e-5, "NWChem")
    with open(os.path.join(calc, "Parameters", "SetupParams"), "a") as handle:
        handle.write("ES.Theory.ECCEQM.DensityFitting|1||1|1|toggle_input\n")
    return "file://" + calc


def makeLevel(project, name, xc, dispersion, on=1):
    """A calculation whose method name is the same for every functional, with
    the functional and dispersion in its settings (on=0: greyed out, unused)."""
    calc = makeCalc(project, name, E_A, "NWChem")
    with open(os.path.join(calc, "Parameters", "SetupParams"), "a") as handle:
        handle.write("ES.Theory.DFT.XCFunctionals|%s||%d|1|menu_input\n" % (xc, on))
        handle.write("ES.Theory.DFT.Dispersion|%s||%d|1|menu_input\n" % (dispersion, on))
    return "file://" + calc


def answers(log, command):
    """What the Organizer answered, "ok ..." or "error: ...", with or without arguments."""
    return re.findall(r"ECCE_TEST_ORGANIZER: %s(?: .*?)?: ((?:ok|error).*)" % re.escape(command), log)


def row(text, label):
    """The numbers of table row `label`: A, B, kJ/mol, kcal/mol, eV."""
    num = r"\s+(-?\d+\.\d+)"
    for line in text.split(" | "):
        m = re.match(re.escape(label) + num * 5 + r"\s*$", line)
        if m:
            return [float(x) for x in m.groups()], line
        m = re.match(re.escape(label) + num * 2 + r"\s+not balanced\s*$", line)
        if m:
            return [float(x) for x in m.groups()], line
    return None, ""


def decimals(line):
    return [len(x.split(".")[1]) for x in re.findall(r"-?\d+\.\d+", line)]


def gibbsByHand(freqs, kelvin, w0):
    """The vibrational part of G in kJ/mol: harmonic, or (w0 > 0) with Grimme's
    interpolation to a free rotor (Chem. Eur. J. 2012, 18, 9955)."""
    h, k, c, na = 6.62607015e-34, 1.380649e-23, 2.99792458e10, 6.02214076e23
    g = 0.0
    for nu in freqs:
        x = h * c * nu / (k * kelvin)
        s = x / (math.exp(x) - 1) - math.log(1 - math.exp(-x))
        if w0:
            share = 1 / (1 + (w0 / nu) ** 4)
            rotor = 0.5 + 0.5 * math.log(math.pi * k * kelvin / (h * c * nu))
            s = share * s + (1 - share) * rotor
        g += x / 2 + x / (math.exp(x) - 1) - s
    return g * k * na * kelvin / 1000


SOFT_A = [25.0, 60.0, 150.0, 1645.0, 3866.0, 3965.0]
SOFT_B = [90.0, 130.0, 310.0, 1600.0, 3800.0, 3900.0]
OWN_DG = 0.0015     # hartree: what the "program" of the two calculations found


def thermoCase(display, project, data):
    """#692: G for a chosen treatment and its spread equal ecce-thermo's reaction mode."""
    sys.path.insert(0, os.path.join(ROOT, "tests", "launch"))
    import thermo_panel_test as tp
    a = tp.makeThermoCalc(project, "soft-a", SOFT_A)
    b = tp.makeThermoCalc(project, "soft-b", SOFT_B)
    own = os.path.join(b, "Props", "EGIBBS")
    text = open(own).read()
    with open(own, "w") as handle:
        handle.write(re.sub(r">\s*(-\d+\.\d+)", lambda m: ">%.8f" % (float(m.group(1)) + OWN_DG), text))
    ua, ub = "file://" + a, "file://" + b
    home = tempfile.mkdtemp(prefix="ecce-compare-home-")
    try:
        env = dict(os.environ, ECCE_HOME=apps.INSTALL, ECCE_REALUSERHOME=home)
        ref = json.loads(subprocess.run(
            [os.path.join(apps.INSTALL, "bin", "ecce-thermo"), ua, ub, "--json",
             "--reaction", "soft-a->soft-b"], env=env, capture_output=True,
            text=True).stdout)
    finally:
        shutil.rmtree(home, ignore_errors=True)
    return ua, ub, ref


def run(display, pngs):
    data = tempfile.mkdtemp(prefix="ecce-compare-data-")
    work = tempfile.mkdtemp(prefix="ecce-compare-")
    try:
        project = os.path.join(data, "users", "local", "compare-test")
        os.makedirs(project)
        shutil.copy(PROJECT_META, os.path.join(project, ".ecce-meta"))
        a = makeCalc(project, "water-a", E_A, "NWChem")
        b = makeCalc(project, "water-b", E_B, "ORCA")
        c = makeCalc(project, "water-c", None, "NWChem")
        ua, ub, uc = ("file://" + p for p in (a, b, c))
        tua, tub, ref = thermoCase(display, project, data)
        # A saddle point, as planar s-cis butadiene is: one imaginary mode.
        import thermo_panel_test as tp
        usad = "file://" + tp.makeThermoCalc(project, "saddle", [-127.0] + SOFT_A[1:])
        uf, uf2 = makeFitted(project, "water-fitted"), makeFitted(project, "water-fitted-2")
        # Functional and dispersion under the keys Gaussian and NWChem use.
        ux = makeLevel(project, "water-b3lyp-d3", "B3LYP (hybrid)", "Grimme D3(BJ)")
        un = makeLevel(project, "water-b3lyp", "B3LYP (hybrid)", "None")
        um = makeLevel(project, "water-m06", "M06-2X (hybrid meta-GGA)", "Grimme D3(BJ)")
        uo1 = makeLevel(project, "water-off-1", "B3LYP (hybrid)", "None", on=0)
        uo2 = makeLevel(project, "water-off-2", "PBE0 (hybrid)", "None", on=0)
        reactions = os.path.join(work, "reactions.txt")
        with open(reactions, "w") as handle:
            handle.write("%s -> %s\n" % (tua, tub))
        cmds = os.path.join(work, "commands")
        with open(cmds, "w") as handle:
            handle.write("\n".join([
                "compareenergies %s %s" % (ua, ub),
                "compareenergies %s %s" % (ua, uc),
                "compareenergies %s 2*%s" % (ua, ub),
                "comparedialog %s %s %s" % (ua, ub, os.path.join(pngs, "compare-energies.png")),
                "compareenergies %s %s stored" % (tua, tub),
                "compareenergies %s %s qrrho-grimme:200" % (tua, tub),
                "compareenergies %s %s" % (ua, uf),
                "compareenergies %s %s" % (uf, uf2),
                "compareenergies %s %s" % (ux, un),
                "compareenergies %s %s" % (ux, um),
                "compareenergies %s %s" % (uo1, uo2),
                "compareenergies %s %s head-gordon" % (tua, tub),
                "compareenergies %s %s stored" % (usad, tub),
                "comparedialog %s %s %s" % (ua, uf, os.path.join(pngs, "compare-fitted.png")),
                # One setting for all windows (#1512): the default, a choice made
                # while the window is open, and the next window.
                "gibbstreatment",
                "comparedialog %s %s -" % (tua, tub),
                "reactionoverview %s -" % reactions,
                "comparedialog %s %s - - rrho" % (tua, tub),
                "reactionoverview %s -" % reactions,
                "gibbstreatment nonsense",
                "comparedialog %s %s %s - - 2 4" % (ua, ub, os.path.join(pngs, "compare-voltage.png")),
            ]) + "\n")
        result = apps.run(display, "organizer", windowTimeout=60, settle=300, ready=apps.organizer_done(cmds),
                          env={"ECCE_TEST_ORGANIZER": cmds,
                               "ECCE_ORGANIZER_OPEN": "file://" + a,
                               "ECCE_LOCAL_DATA": data})
        log = result.log or ""
        if result.crashed:
            check(False, "the Organizer ran", "CRASHED (%s)" % result.signalName)
            return
        ab = answers(log, "compareenergies")
        dlg = answers(log, "comparedialog")
        thermo, fitted, level, hg, sad = ab[3:5], ab[5:7], ab[7:10], ab[10:11], ab[11:]
        ab = ab[:3]
        if not check(len(ab) == 3 and len(dlg) == 5 and len(thermo) == 2 and len(fitted) == 2 and
                     len(level) == 3 and len(hg) == 1 and len(sad) == 1, "every command answered",
                     run_tests._tail(log, 30)):
            return
        for line in ab + fitted + dlg:
            print("      " + line)
        withBoth, withNone, withTwo = ab
        delta = E_B - E_A
        vals, line = row(withBoth, "E")
        if check(vals is not None, "A against B: the E row", withBoth):
            check(abs(vals[0] - E_A) < 1e-6 and abs(vals[1] - E_B) < 1e-6,
                  "A against B: both sums in Hartree", line)
            check(abs(vals[2] - delta * KJ) < 0.06 and abs(vals[3] - delta * KCAL) < 0.06 and
                  abs(vals[4] - delta * EV) < 0.006, "A against B: kJ/mol, kcal/mol, eV", line)
            check(decimals(line) == [6, 6, 1, 1, 2],
                  "A against B: 6 decimals in Hartree, 1 in kJ/mol and kcal/mol, 2 in eV", line)
        check("needs frequencies" in withBoth, "A against B: rows that need frequencies", withBoth)
        check("Warning: The code differs: A NWChem, B ORCA." in withBoth,
              "A against B: the warning that the code differs", withBoth)
        vals, line = row(withTwo, "E")
        check(vals is not None and abs(vals[1] - 2 * E_B) < 1e-6,
              "A against 2*B: the coefficient is applied", withTwo)
        check(vals is not None and len(vals) == 2 and "not balanced" in line,
              "A against 2*B: 'not balanced' in place of an energy", withTwo)
        check("atoms on the two sides differ" in withTwo,
              "A against 2*B: not a balanced reaction", withTwo)
        check(row(withNone, "E")[0] is None and "water-c: it has no final energy" in withNone,
              "A against C: no table, a note that C has no final energy", withNone)
        volt = re.search(r"with n = 2: (-?[\d.]+) V", dlg[4])
        check(volt and abs(float(volt.group(1)) + delta * EV / 2) < 0.006,
              "n = 2: the voltage is -(B - A)/2 in eV", dlg[4])
        unit = re.search(r"E per formula unit \(4\): \S+ kJ/mol, (-?[\d.]+) eV", dlg[4])
        check(unit and abs(float(unit.group(1)) - delta * EV / 4) < 0.0006,
              "4 formula units: a quarter of B - A", dlg[4])
        check("Voltage" not in dlg[0], "no voltage unless n is given", dlg[0])
        check("-76.010747" in dlg[0] and "Notes:" in dlg[0] and
              "code differs" in dlg[0].split("Notes:")[1],
              "the dialog shows the table and, in its own area, the warning", dlg[0])
        check("Copy:" in dlg[0] and "-76.0107465054" in dlg[0].split("Copy:")[1],
              "the dialog's Copy text keeps full precision", dlg[0])
        mixed = re.search(r"Warning: The method differs: A (.*?), B (.*?)\.", fitted[0])
        check(mixed is not None and mixed.group(2) == mixed.group(1) + " (density fitting)",
              "exact against fitted: the method differs", fitted[0])
        check(row(fitted[1], "E")[0] is not None and "differs" not in fitted[1],
              "fitted against fitted: no warning", fitted[1])
        disp, func, off = level
        check("Warning: The dispersion correction differs: A Grimme D3(BJ), B none." in disp,
              "D3(BJ) against none: the dispersion correction differs", disp)
        check("Warning: The functional differs: A B3LYP (hybrid), B M06-2X (hybrid meta-GGA)." in func,
              "B3LYP against M06-2X: the functional differs", func)
        check(row(off, "E")[0] is not None and "differs" not in off,
              "greyed-out functional and dispersion settings are not compared", off)
        # Truhlar and Head-Gordon change H as well as S: the S row is the
        # treatment's own (dH - dG)/T, as ecce-thermo and Reaction overview give it.
        line = next((l for l in hg[0].split(" | ") if l.startswith("S (")), "")
        got = re.findall(r"-?\d+\.\d+", line)
        want = ref["deltaS_J_mol_K"]["head-gordon"]
        check(len(got) == 1 and abs(float(got[0]) - want) < 0.15,
              "Head-Gordon: delta S equals ecce-thermo's", "%r vs %.2f" % (line, want))
        # As ecce-rate does: a species that is not a minimum is named, and its
        # H and G lack the imaginary mode.
        check("Warning: saddle: 1 imaginary frequency, so it is not a minimum; "
              "its H and G leave that mode out." in sad[0],
              "a species with an imaginary frequency is named", sad[0])
        check("imaginary" not in thermo[0], "minima only: nothing about imaginary modes", thermo[0])
        check("density fitting" in dlg[1] and os.path.exists(os.path.join(pngs, "compare-fitted.png")),
              "the dialog names density fitting", dlg[1])
        spread = ref["spread_kJ_per_mol"]
        for text, treatment in zip(thermo, (None, "qrrho-grimme:200")):
            g = [l for l in text.split(" | ") if l.startswith("G (")]
            nums = [float(x) for x in re.findall(r"-?\d+\.\d+", g[0])] if g else []
            check(len(nums) == 6 and abs(nums[5] - spread) < 0.06,
                  "G spread over treatments equals ecce-thermo's reaction spread (%s)"
                  % (treatment or "code's own G"), "%s vs %.3f" % (g, spread))
            if treatment and len(nums) == 6:
                want = ref["deltaG"][treatment] * KJ
                check(abs(nums[2] - want) < 0.06,
                      "delta G of %s equals ecce-thermo's" % treatment,
                      "%.3f vs %.3f" % (nums[2], want))
        shared, over = answers(log, "gibbstreatment"), answers(log, "reactionoverview")
        check(len(shared) == 2 and shared[0].endswith("ok qrrho-grimme:100") and
              "no treatment nonsense" in shared[1], "the default treatment is Grimme at 100 cm-1", repr(shared))
        if check(len(over) == 2, "Reaction overview answered twice", repr(over)):
            for i, (w0, words) in enumerate(((100.0, "Grimme qRRHO"), (0, "treated with RRHO"))):
                want = gibbsByHand(SOFT_B, 298.15, w0) - gibbsByHand(SOFT_A, 298.15, w0)
                # The row has the spread as a sixth number.
                line = next((l for l in dlg[2 + i].split(" | ") if l.startswith("G (")), "")
                vals = [float(x) for x in re.findall(r"-?\d+\.\d+", line)]
                check(len(vals) == 6 and abs(vals[2] - want) < 0.06,
                      "Energy Calculator: delta G as computed by hand (w0 = %g)" % w0,
                      "%s vs %.3f" % (line, want))
                m = re.search(r"\bdG (-?\d+\.\d+)", over[i])
                check(m is not None and abs(float(m.group(1)) - want) < 0.02,
                      "Reaction overview: the same delta G (w0 = %g)" % w0,
                      "%s vs %.3f" % (m and m.group(0), want))
                own = OWN_DG * KJ
                check(words in dlg[2 + i] and "own \u0394G is %.1f kJ/mol" % own in dlg[2 + i],
                      "Energy Calculator says the treatment and the program's own value", dlg[2 + i])
                check("The program's own dG %.2f" % own in over[i],
                      "Reaction overview gives the program's own value", over[i][:600])
        png = os.path.join(pngs, "compare-energies.png")
        check(os.path.exists(png) and os.path.getsize(png) > 1000, "saved the dialog's capture")
    finally:
        shutil.rmtree(data, ignore_errors=True)
        shutil.rmtree(work, ignore_errors=True)


def main():
    def checkApp(display, name, results, verbose=False):
        keep = os.environ.get("ECCE_COMPARE_PNGS")
        pngs = keep or tempfile.mkdtemp(prefix="ecce-compare-png-")
        os.makedirs(pngs, exist_ok=True)
        try:
            run(display, pngs)
        finally:
            if not keep:
                shutil.rmtree(pngs, ignore_errors=True)
        if failures:
            results.fail("compare", "compare energies wrong: %s" % ", ".join(failures))
    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "organizer"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
