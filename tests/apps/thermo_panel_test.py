#!/usr/bin/env python3
"""Thermochemistry panel (#692), headless, with the tree's binaries.

    tests/apps/thermo_panel_test.py [--build build-cmake] [--png DIR]

A frequency calculation (stored Gaussian-16-labelled results: the water thermochemistry
scalars of the Gaussian fixture, plus constructed low frequencies so that the
treatments differ) is opened in the Builder.  The script command "thermo"
chooses a treatment, temperature and standard state in the panel and prints
what it shows; for each treatment, and for 1 M at another temperature, the
numbers must equal `ecce-thermo --json` run on the same calculation.  The
code's own G stays as stored.  Exit status 77 (skip) without Xvfb, import or
binaries.
"""

import argparse
import json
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
from harness import say  # noqa: E402

def check(ok, what, detail=""):
    if not bo.check(ok, what) and detail:
        say("      " + detail)
    return ok
FIX = os.path.join(HERE, "fixtures")
TREATMENTS = ["rrho", "qrrho-grimme:50", "qrrho-grimme:100", "qrrho-grimme:200",
              "truhlar", "head-gordon"]
NS = "http://www.emsl.pnl.gov/ecce:"


def makeThermoCalc(project, name, freqs, code="ORCA"):
    """A water frequency calculation whose stored frequencies are `freqs`."""
    calc = os.path.join(project, name)
    shutil.rmtree(calc, ignore_errors=True)
    shutil.copytree(os.path.join(FIX, "calc-water-freq-g16"), calc, symlinks=True)
    shutil.copy(os.path.join(FIX, "calc-water-vib", "Props", "VIBFREQ"),
                os.path.join(calc, "Props", "VIBFREQ"))
    shutil.copy(os.path.join(REPO, "tests", "thermo", "fixtures", "h2o", "Props", "PNTGRP"),
                os.path.join(calc, "Props", "PNTGRP"))
    with open(os.path.join(calc, "Props", "VIBFREQ"), "w") as f:
        f.write('<?xml version="1.0" encoding="UTF-8" standalone="yes" ?>\n'
                '<vector name="VIBFREQ" rowLabel="Normal Mode" rowLabels="%s" '
                'rows="%d" units="cm-1">%s</vector>\n' % (
                    " ".join("%d-A" % (i + 1) for i in range(len(freqs))),
                    len(freqs), "   ".join("%.4f" % v for v in freqs)))
    meta = os.path.join(calc, ".ecce-meta")
    lines = []
    for line in open(meta).read().splitlines():
        if line.startswith(".\t" + NS + "application\t"):
            line = ".\t%sapplication\t\t%s" % (NS, code)
        lines.append(line)
    open(meta, "w").write("\n".join(lines) + "\n")
    return calc


def cli(env, url, *extra):
    out = subprocess.run([os.path.join(env["ECCE_HOME"], "bin", "ecce-thermo"), url,
                          "--json"] + list(extra), env=env, capture_output=True,
                         text=True).stdout
    return json.loads(out)[0]["treatments"]


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", default=os.path.join(REPO, "build-cmake"))
    ap.add_argument("--png")
    ap.add_argument("--size", default="1366x768")
    ap.add_argument("--keep", action="store_true")
    args = ap.parse_args()
    build = os.path.abspath(args.build)
    for tool in ("Xvfb", "import"):
        if not shutil.which(tool, path=os.environ.get("PATH", "") + os.pathsep + "/usr/sbin"):
            harness.skip("%s is not installed" % tool)
    harness.prerequisites(build, ())
    for exe in bo.GUI + ("ecce-thermo",):
        if not os.access(os.path.join(build, exe), os.X_OK):
            harness.skip("%s is not built in %s" % (exe, build))
    import xdisplay

    s = harness.Session(build, "thermopanel", {}, local=True, keep=args.keep)
    png = args.png or os.path.join(s.state, "png")
    os.makedirs(png, exist_ok=True)
    for exe in bo.GUI + ("ecce-thermo",):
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
        xdisplay.SCREEN = args.size + "x24"
        display = xdisplay.Display().__enter__()
        env = s.env({"DISPLAY": display.name, "GTK_THEME": "Adwaita",
                     "PATH": wrappers + os.pathsep + s.env()["PATH"]})
        project = os.path.join(s.localData(), "users", "local", "qm")
        os.makedirs(project, exist_ok=True)
        shutil.copy(bo.PROJECT_META, os.path.join(project, ".ecce-meta"))
        calc = makeThermoCalc(project, "soft", [0.3, 25.0, 60.0, 150.0, 1645.0, 3866.0, 3965.0],
                              code="Gaussian-16")
        url = "file://" + calc
        cenv = dict(env, ECCE_HOME=s.home)

        want = {}
        cmds = ["wait 6000", "thermolayout", "shot panel"]
        cases = [(t, 298.15, False) for t in TREATMENTS] + [("qrrho-grimme:100", 350.0, True)]
        for t, T, molar in cases:
            extra = ["--T", "%.2f" % T] + (["--standard-state", "1M"] if molar else [])
            want[(t, T, molar)] = cli(cenv, url, *extra)[t]
            cmds.append("thermo %s %.2f %s" % (t, T, "1M" if molar else "1atm"))
        # The 1 M note is the long one: picture how it wraps (#908).
        cmds.extend(["shot panel1m", "thermolayout"])
        # The energy unit (#520): other unit in the open panel, then the first treatment again.
        units = (("kcal/mol", 1 / 4.184, 3), ("Hartree", 1 / 2625.4996394799, 6))
        for name, _, _ in units:
            cmds.extend(["energyunit " + name, "thermo %s 298.15 1atm" % TREATMENTS[0], "shot unit" + name[:2]])
        cmds.append("quit")
        audit = os.path.join(png, "clip.tsv")
        open(audit, "w").close()
        text, shots = bo.runScript(
            s, display, env, wrappers, ["-context", url + "/"], cmds, png, "thermo",
            {"ECCE_PANEL_MODE": "detail", "ECCE_OPEN_PANEL": "Thermochemistry",
             "ECCE_PANEL_FULLSCREEN": "1", "ECCE_CLIP_AUDIT": audit})
        with open(os.path.join(png, "builder.log"), "w") as f:
            f.write(text)
        check("panel" in shots, "panel screenshot captured")
        widths = re.findall(r"thermolayout (row|col)=(\d+) width=(\d+) text=(\d+)", text)
        # Two grids (H/S/G 3x2, contributions 5x5), reported twice.
        check(len(widths) == 2 * (5 + 10), "row-label and header widths reported before and after changes")
        for kind, index, width, extent in widths:
            check(int(width) >= int(extent), "%s %s fits its full label" % (kind, index),
                  "width=%s text=%s" % (width, extent))
        scrolls = re.findall(r"thermolayout viewport=(\d+) content=(\d+) scroll=(\d+) thumb=(\d+)", text)
        check(len(scrolls) == 4, "horizontal scrolling reported")
        for viewport, content, scroll, thumb in scrolls:
            check(int(content) <= int(viewport) or int(scroll) > int(thumb),
                  "columns wider than the viewport can scroll horizontally")
        heights = re.findall(r"thermolayout height=(\d+) rows=(\d+)", text)
        check(len(heights) == 4 and all(int(h) >= int(rows) for h, rows in heights),
              "all rows of both tables are shown, none squeezed", str(heights))
        # The panel body scrolls instead: content taller than the view needs a scroll range.
        bodies = re.findall(r"thermolayout body client=(\d+) virtual=(\d+) scrollrange=(\d+)", text)
        check(len(bodies) == 2 and all(int(v) <= int(c) or int(r) > 0 for c, v, r in bodies),
              "the panel scrolls when both tables do not fit", str(bodies))
        findings = [line for line in open(audit) if line.startswith("FINDING\t")]
        check(not findings, "Thermochemistry controls pass the clipping audit", "".join(findings))
        check("segmentation" not in text.lower(), "no crash")
        got = re.findall(r"BUILDER: thermo (\S+) H=(\S+) S=(\S+) G=(\S+) (ok|failed.*)", text)
        check(len(got) == len(cases) + 2, "every thermo command answered", text[-1500:])
        # ecce-thermo runs beside the window: the last choice wins, also when
        # an older one is still running, and a closed panel takes the answer along.
        t0 = TREATMENTS[0]
        late, _ = bo.runScript(
            s, display, env, wrappers, ["-context", url + "/"],
            ["wait 6000", "thermo %s 350 1M now" % t0, "thermo %s 298.15 1atm now" % t0, "thermo shown now",
             "wait 5000", "thermo shown now", "thermo %s 350 1M now" % t0,
             "context " + url.rsplit("/", 1)[0] + "/none", "wait 3000", "info", "quit"],
            png, "late", {"ECCE_PANEL_MODE": "detail", "ECCE_OPEN_PANEL": "Thermochemistry",
                          "ECCE_TEST_BACKGROUND_MS": "1500"})
        with open(os.path.join(png, "late.log"), "w") as f:
            f.write(late)
        seen = re.findall(r"BUILDER: thermo (\S+) H=(\S+) S=(\S+) G=(\S+) (ok|failed.*)", late)
        check(len(seen) == 5 and "being calculated" in seen[2][4], "the table says that it is being calculated", str(seen))
        check(len(seen) == 5 and seen[3][4] == "ok" and
              abs(float(seen[3][3]) - want[(t0, 298.15, False)]["G"]) < 2e-6,
              "the answer to the last choices is shown, not to the older ones", str(seen))
        check("CONTEXTS:" in late.split("BUILDER: thermo ")[-1], "a panel closed before its answer does no harm", late[-800:])
        for (t, T, molar), g in zip(cases, got):
            w = want[(t, T, molar)]
            ok = (g[0] == t and g[4] == "ok" and abs(float(g[1]) - w["H"]) < 2e-6 and
                  abs(float(g[2]) - w["S"]) < 2e-3 and abs(float(g[3]) - w["G"]) < 2e-6)
            check(ok, "%s at %.2f K%s: H, S, G equal ecce-thermo" % (
                t, T, ", 1 M" if molar else ""), str(g))
        # Contributions table (#1044): each case prints five rows after its thermo line.
        contrib = re.findall(r"BUILDER: thermocontrib (\w+)\|([^|]*)\|([^|]*)\|([^|]*)\|([^|]*)\|([^|\n]*)", text)
        contrib = [c for c in contrib if c[0] != "columns"]
        heads = re.findall(r"BUILDER: thermocontrib columns\|([^|]*)\|([^|]*)\|", text)
        extra = contrib[5 * len(cases):]
        contrib = contrib[:5 * len(cases)]
        check(heads[:1] == [("U (kJ/mol)", "U + ZPE (kJ/mol)")], "a new user sees kJ/mol", str(heads[:1]))
        for k, (name, factor, dec) in enumerate(units):
            now = {r[0]: r[1:] for r in extra[5 * k:5 * k + 5]}
            w = want[(TREATMENTS[0], 298.15, False)]
            check(heads[len(cases) + k:len(cases) + k + 1] == [("U (%s)" % name, "U + ZPE (%s)" % name)],
                  name + ": the columns name the unit", str(heads))
            check("Vibrational" in now and now["Vibrational"][1] == "%.*f" % (dec, (w["U_vib"] + w["ZPE"]) * factor)
                  and abs(float(now["Vibrational"][2]) - w["S_vib"]) < 2e-3,
                  name + ": energies converted, entropy not", str(now))
        check(len(contrib) == 5 * len(cases), "every thermo command printed the contributions table",
              str(len(contrib)))
        R = 8.314462618
        for k, (t, T, molar) in enumerate(cases):
            rows = {r[0]: r[1:] for r in contrib[5 * k:5 * k + 5]}
            w = want[(t, T, molar)]
            if not check(set(rows) == {"Translational", "Rotational", "Vibrational", "Electronic", "Total"},
                         "contribution rows %s %.2f" % (t, T), str(rows)):
                continue
            exp = {"Translational": (w["U_trans"], w["U_trans"], w["S_trans"], w["Cv_trans"]),
                   "Rotational": (w["U_rot"], w["U_rot"], w["S_rot"], w["Cv_rot"]),
                   "Vibrational": (w["U_vib"], w["U_vib"] + w["ZPE"], w["S_vib"], w["Cv_vib"]),
                   "Electronic": (0.0, 0.0, w["S_elec"], w["Cv_elec"]),
                   "Total": (w["U_trans"] + w["U_rot"] + w["U_vib"],
                             w["U_trans"] + w["U_rot"] + w["U_vib"] + w["ZPE"], w["S"], w["Cv"])}
            bad = [(n, rows[n], e) for n, e in exp.items()
                   if any(abs(float(rows[n][i]) - e[i]) > 2e-3 for i in range(4))]
            check(not bad, "%s at %.2f K%s: the contributions equal ecce-thermo" % (
                t, T, ", 1 M" if molar else ""), str(bad))
            check(abs(float(rows["Total"][4]) - w["Cp"]) < 2e-3 and abs(w["Cp"] - w["Cv"] - R) < 1e-4,
                  "%s at %.2f K: C_P = C_V + R" % (t, T), str(rows["Total"]))
            check(abs(float(rows["Translational"][0]) - 1.5 * R * T / 1000) < 2e-3 and
                  abs(float(rows["Rotational"][0]) - 1.5 * R * T / 1000) < 2e-3 and
                  abs(float(rows["Translational"][3]) - 1.5 * R) < 2e-3,
                  "%s at %.2f K: U_trans = U_rot = 3/2 RT, Cv_trans = 3/2 R (non-linear)" % (t, T),
                  str(rows))
        # The treatments must differ for these soft modes, or the test proves nothing.
        gs = set(round(want[(t, 298.15, False)]["G"], 6) for t in TREATMENTS)
        check(len(gs) >= 4, "the treatments give different G for soft modes", str(gs))
        stored = open(os.path.join(calc, "Props", "EGIBBS")).read()
        check(stored == open(os.path.join(FIX, "calc-water-freq-g16", "Props", "EGIBBS")).read(),
              "the code's own G is untouched")
        # Symmetry (#854): a stored THERMOSIGMA is the number the code used.
        with open(os.path.join(calc, "Props", "THERMOSIGMA"), "w") as f:
            f.write('<?xml version="1.0" encoding="UTF-8" standalone="yes" ?>\n'
                    '<value name="THERMOSIGMA" units="NA">4</value>\n')
        def sym(*extra):
            out = subprocess.run([os.path.join(cenv["ECCE_HOME"], "bin", "ecce-thermo"), url,
                                  "--json", "--symmetry-tolerance", "0"] + list(extra),
                                 env=cenv, capture_output=True, text=True).stdout
            return json.loads(out)[0]
        a = sym()
        check(a["symmetryNumber"] == 4 and "printed by Gaussian-16" in a["symmetry"],
              "the code's printed symmetry number is used and named", a["symmetry"])
        b = sym("--symmetry-number", "3")
        check(b["symmetryNumber"] == 3 and "set by you" in b["symmetry"],
              "a symmetry number override is applied", b["symmetry"])
        c = sym("--rotor", "linear")
        check("linear rotor" in c["symmetry"] and "non-linear" not in c["symmetry"],
              "a linear rotor can be chosen", c["symmetry"])
        check(len({a["treatments"]["rrho"]["S"], b["treatments"]["rrho"]["S"],
                   c["treatments"]["rrho"]["S"]}) == 3,
              "sigma and rotor change the entropy")
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()
    failures = bo.failures
    say("FAILED: " + "; ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
