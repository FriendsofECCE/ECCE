#!/usr/bin/env python3
"""The Builder on ECCE-QM Geometry and Vibration runs of water, headless, with
the tree's own binaries.

    tests/apps/ecceqm_vib_builder_test.py [--build build-cmake] [--png DIR]

The calculations are tests/ecceqm/fixtures/h2o-geometry, h2o-vibration and
h2o-geovib, made by tests/launch/ecceqm_test.py --export from real runs of the
bundled engine (B3LYP/6-31G*, local data mode).

  * Vibration, GeoVib: the Vibrational Frequencies panel opens with the IR
    spectrum pane; the sticks the canvas holds (ECCE_SPECTRUM_DUMP) are the
    three vibrations of the output file with its frequencies and intensities,
    nothing at the translations and rotations, and a click on a stick selects
    the mode, as for ORCA (tests/spectrum/capture.py).
  * Geometry, GeoVib: the Geometry Trace panel opens on the optimisation's
    steps; the window is photographed.

Screenshots go to --png (default: the run's state directory).  No synthetic
input: the Builder is driven by its own script hooks.  Exit status 77 (skip)
without Xvfb, import, python3-pil/numpy or the built binaries.
"""

import argparse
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

FIXTURES = os.path.join(REPO, "tests", "ecceqm", "fixtures")
PROJECT_META = bo.PROJECT_META
check = bo.check


def install(s, names):
    data = s.localData()
    project = os.path.join(data, "users", "local", "qm")
    os.makedirs(project, exist_ok=True)
    shutil.copy(PROJECT_META, os.path.join(project, ".ecce-meta"))
    urls = {}
    for name in names:
        calc = os.path.join(project, name)
        shutil.rmtree(calc, ignore_errors=True)
        shutil.copytree(os.path.join(FIXTURES, name), calc, symlinks=True)
        urls[name] = "file://" + calc + "/"
    return urls


def outputVibrations(name):
    """(frequency, intensity) of the real vibrations, read straight from the
    stored engine output."""
    path = os.path.join(FIXTURES, name, "Outputs", "ecceqm.qmout")
    text = open(path).read()
    ntr = int(re.search(r"^vib_transrot (\d+)", text, re.M).group(1))
    rows = re.search(r"begin vibrations.*?\n(.*?)end vibrations", text, re.S).group(1).splitlines()
    return [(float(r.split()[1]), float(r.split()[2])) for r in rows][ntr:]


def readSticks(path):
    sticks, click = [], None
    for line in open(path):
        f = line.split()
        if f[:2] == ["stick", "ir"]:
            sticks.append((int(f[2]), float(f[3]), float(f[4])))
        elif f[:2] == ["click", "mode"]:
            click = line.strip()
    return sticks, click


def vibrationCase(s, display, env, wrappers, png, urls, name, click):
    say("Vibrational Frequencies panel, %s" % name)
    dump = os.path.join(s.state, "spectrum-%s.dump" % name)
    if os.path.exists(dump):
        os.unlink(dump)
    lines = ["background 1 1 1", "wait 4000", "shot vib-" + name, "quit"]
    text, shots = bo.runScript(
        s, display, env, wrappers, ["-context", urls[name]], lines, png, name,
        {"ECCE_PANEL_MODE": "detail", "ECCE_OPEN_PANEL": "Vibrational Frequencies",
         "ECCE_SPECTRUM_DUMP": dump, "ECCE_SPECTRUM_CLICK": str(click)})
    if not check(os.path.exists(dump) and os.path.getsize(dump) > 0,
                 "the spectrum canvas dumped what it holds"):
        say(text[-2000:])
        return
    sticks, clicked = readSticks(dump)
    want = outputVibrations(name)
    check(len(sticks) == len(want),
          "%d IR sticks for %d vibrations (none for translations/rotations)" % (len(sticks), len(want)))
    for (mode, nu, inten), (wnu, wint) in zip(sticks, want):
        check(abs(nu - wnu) < 0.01 and abs(inten - wint) <= 1e-3 * max(1.0, wint),
              "mode %d: %.4f cm-1, %.4f km/mol; output file %.4f, %.4f" % (mode, nu, inten, wnu, wint))
    check(clicked is not None and "table row %d" % click in clicked,
          "a click on stick %d selects that mode: %s" % (click, clicked))
    check("crash" not in text.lower() and "segmentation" not in text.lower(), "no crash in the Builder log")
    check("vib-" + name in shots, "the window was photographed")


def softNoteCase(s, display, env, wrappers, png, urls):
    """#1042: a GeoVib run with a small imaginary mode says it stopped at a
    saddle; a clean minimum and a Vibration run with the same mode do not."""
    for name, shown in (("soft-geovib", True), ("soft-geovib-clean", False),
                        ("soft-vibration", False)):
        say("note on a small imaginary mode, %s" % name)
        text, _ = bo.runScript(
            s, display, env, wrappers, ["-context", urls[name]],
            ["wait 4000", "vibnote"] +
            (["framesize 900 560", "wait 800", "paneloverlaps",
              "paneltoggle Table", "wait 800", "paneloverlaps", "shot low"]
             if shown else []) + ["quit"], png, name,
            {"ECCE_PANEL_MODE": "detail", "ECCE_OPEN_PANEL": "Vibrational Frequencies"})
        m = re.search(r"BUILDER: vibnote shown=(\d) view=\S+ text=(.*)", text)
        if not check(m is not None, "%s: the panel answered vibnote" % name):
            say(text[-1500:])
            continue
        check(m.group(1) == ("1" if shown else "0"), "%s: note shown=%s" % (name, m.group(1)))
        if shown:
            check(m.group(2).startswith("1 small imaginary mode (\u221265 cm\u207b\u00b9): the optimisation "
                                        "stopped at a saddle") and "Displace..." in m.group(2), m.group(2))
            # A low, narrow window: the note, the table and the controls stay
            # beside each other and the panel scrolls (#1513).
            low = re.findall(r"BUILDER: paneloverlaps (\d+) pane (\d+)x(\d+)", text)
            check(len(low) == 2 and all(n == "0" for n, _, _ in low),
                  "low window, spectrum and table: no control covers another (%s; %s)"
                  % (low, re.findall(r"BUILDER: overlap (.*)", text)))


def forgetView(s):
    """Drop the remembered Graph/Table choice (NMode/View), which an earlier
    scene's toggle leaves in wxbuilder.ini and which decides the next open."""
    ini = os.path.join(s.state, ".ECCE", "wxbuilder.ini")
    if not os.path.exists(ini):
        return
    out, section = [], ""
    for line in open(ini).read().splitlines():
        if line.startswith("["):
            section = line.strip()
        if section == "[NMode]" and line.startswith("View="):
            continue
        out.append(line)
    open(ini, "w").write("\n".join(out) + "\n")


def noIntensityCase(s, display, env, wrappers, png, urls):
    """#1558: frequencies without intensities open on the Table, with the
    wavenumbers in plain view; with intensities the panel opens on Spectrum."""
    for name, view in (("no-intensities", "table"), ("h2o-vibration", "spectrum")):
        say("opening view, %s" % name)
        forgetView(s)
        text, _ = bo.runScript(
            s, display, env, wrappers, ["-context", urls[name]],
            # softNoteCase left a 900 x 560 window in wxbuilder.ini, too low
            # for a spectrum (#1568 shows the table there): give it room.
            ["wait 4000", "framesize 1400 900", "wait 2000", "vibnote", "quit"], png, "view-" + name,
            {"ECCE_PANEL_MODE": "detail", "ECCE_OPEN_PANEL": "Vibrational Frequencies"})
        m = re.search(r"BUILDER: vibnote shown=\d view=(\S+)", text)
        if not check(m is not None, "%s: the panel answered vibnote" % name):
            say(text[-1500:])
            continue
        check(m.group(1) == view, "%s opens on the %s (got %s)" % (name, view, m.group(1)))


def makeSoftVariants(urls, s):
    """Copies of h2o-geovib/h2o-vibration whose first vibration is -65.3."""
    project = os.path.join(s.localData(), "users", "local", "qm")
    for new, src, soft in (("soft-geovib", "h2o-geovib", True),
                           ("soft-geovib-clean", "h2o-geovib", False),
                           ("soft-vibration", "h2o-vibration", True)):
        calc = os.path.join(project, new)
        shutil.rmtree(calc, ignore_errors=True)
        shutil.copytree(os.path.join(FIXTURES, src), calc, symlinks=True)
        if soft:
            vf = os.path.join(calc, "Props", "VIBFREQ")
            text = open(vf).read()
            text = re.sub(r">\s*0\.0000(\s)", r">-65.3000\1", text, count=1)
            open(vf, "w").write(text)
        urls[new] = "file://" + calc + "/"
    # Frequencies whose IR intensities are all zero: a code that did not
    # compute them (or a homonuclear diatomic).
    calc = os.path.join(project, "no-intensities")
    shutil.rmtree(calc, ignore_errors=True)
    shutil.copytree(os.path.join(FIXTURES, "h2o-vibration"), calc, symlinks=True)
    ir = os.path.join(calc, "Props", "VIBIR")
    text = open(ir).read()
    text = re.sub(r"(?<=[\s>])\d+\.\d+", "0.0000", text)
    open(ir, "w").write(text)
    urls["no-intensities"] = "file://" + calc + "/"


def factorCase(s, display, env, wrappers, png, urls, name):
    """#604: the Freq. factor is not remembered, accepts a decimal comma and
    the line under the plot quotes both wavenumbers."""
    say("Freq. factor, %s" % name)
    want = outputVibrations(name)
    ini = os.path.join(s.state, ".ECCE", "wxbuilder.ini")
    os.makedirs(os.path.dirname(ini), exist_ok=True)
    with open(ini, "w") as h:
        h.write("[NMode]\nScale=0.5\n")
    dump = os.path.join(s.state, "spectrum-factor.dump")
    if os.path.exists(dump):
        os.unlink(dump)
    lines = ["wait 4000", "specclick 8", "specfactor 0,96", "specfactor 1",
             "quit"]
    text, _ = bo.runScript(
        s, display, env, wrappers, ["-context", urls[name]], lines, png, "factor",
        {"ECCE_PANEL_MODE": "detail", "ECCE_OPEN_PANEL": "Vibrational Frequencies",
         "ECCE_SPECTRUM_DUMP": dump})
    sticks, _ = readSticks(dump)
    check(len(sticks) == len(want) and all(abs(nu - w[0]) < 0.01 for (_, nu, _), w in zip(sticks, want)),
          "a stored NMode/Scale=0.5 is ignored: sticks at the output file's frequencies")
    check(re.search(r"scale 1$", open(dump).readline().strip()) is not None,
          "the panel opens at factor 1")
    rows = re.findall(r"BUILDER: specfactor field '([^']*)' scale (\S+) sticks ((?:\d+:\S+ ?)+) detail '([^']*)'", text)
    if not check(len(rows) == 2, "two specfactor reports"):
        say(text[-1500:])
        return
    field, scale, st, detail = rows[0]
    got = [float(x.split(":")[1]) for x in st.split()]
    check(field == "0.96" and abs(float(scale) - 0.96) < 1e-12,
          "'0,96' is read as 0.96 and the field shows %s" % field)
    check(len(got) == len(want) and all(abs(g - 0.96 * w[0]) < 0.01 for g, w in zip(got, want)),
          "sticks at 0.96 x frequency: %s" % got)
    m = re.search(r"([\d.]+) cm\S+ \(scaled ([\d.]+)\)", detail)
    check(m is not None and abs(float(m.group(2)) - 0.96 * float(m.group(1))) < 0.06,
          "the detail line shows both values: %s" % detail)
    check("scaled" not in rows[1][3], "at factor 1 the detail line has no scaled value: %s" % rows[1][3])


def traceCase(s, display, env, wrappers, png, urls, name):
    say("Geometry Trace panel, %s" % name)
    lines = ["background 1 1 1", "wait 4000", "shot trace-" + name, "quit"]
    text, shots = bo.runScript(
        s, display, env, wrappers, ["-context", urls[name]], lines, png, "trace-" + name,
        {"ECCE_PANEL_MODE": "detail", "ECCE_OPEN_PANEL": "Geometry Trace"})
    check("trace-" + name in shots, "the window was photographed")
    check("no property panel named" not in text, "the Builder offers a Geometry Trace panel")
    check("crash" not in text.lower() and "segmentation" not in text.lower(), "no crash in the Builder log")
    steps = len(re.findall(r"<step number=", open(os.path.join(FIXTURES, name, "Props", "TEVEC")).read()))
    check(steps >= 3, "the energy trace has %d steps" % steps)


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
    try:
        import numpy  # noqa: F401
        from PIL import Image  # noqa: F401
    except ImportError:
        harness.skip("python3-pil and python3-numpy are needed")
    harness.prerequisites(build, ())
    for exe in bo.GUI:
        if not os.access(os.path.join(build, exe), os.X_OK):
            harness.skip("%s is not built in %s" % (exe, build))
    for name in ("h2o-geometry", "h2o-vibration", "h2o-geovib"):
        if not os.path.isdir(os.path.join(FIXTURES, name)):
            harness.skip("fixture %s is missing" % name)
    import xdisplay

    s = harness.Session(build, "ecceqmvib", {}, local=True, keep=args.keep)
    png = args.png or os.path.join(s.state, "png")
    os.makedirs(png, exist_ok=True)
    say("screenshots: %s" % png)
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
        say("X display %s" % display.name)
        env = s.env({"DISPLAY": display.name, "GTK_THEME": "Adwaita",
                     "PATH": wrappers + os.pathsep + s.env()["PATH"]})
        urls = install(s, ("h2o-geometry", "h2o-vibration", "h2o-geovib"))
        vibrationCase(s, display, env, wrappers, png, urls, "h2o-vibration", 8)
        vibrationCase(s, display, env, wrappers, png, urls, "h2o-geovib", 8)
        factorCase(s, display, env, wrappers, png, urls, "h2o-vibration")
        makeSoftVariants(urls, s)
        softNoteCase(s, display, env, wrappers, png, urls)
        noIntensityCase(s, display, env, wrappers, png, urls)
        traceCase(s, display, env, wrappers, png, urls, "h2o-geometry")
        traceCase(s, display, env, wrappers, png, urls, "h2o-geovib")
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()
    failures = bo.failures
    say("FAILED: " + "; ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
