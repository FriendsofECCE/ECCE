#!/usr/bin/env python3
"""A Martini 3 bilayer (#1201) run by GROMACS through ECCE, stored as beads.

The bilayer builder of the MARTINI pack makes 36 POPC in water; gmx minimises
it; the constant-pressure run after that is made in ECCE from its files,
launched and followed by the real job monitor.  Then:

  * the structure ECCE shows has the beads: count, bonds, types and radii;
  * the frames are stored as BEADTRACE, each with its box;
  * the structure has the coordinates and the cell of the last frame;
  * MD Analysis offers the analysis the pack brings and draws what
    ecce-gmxanalysis prints, its field in ns and one plot for each unit.

    tests/launch/martini_test.py [--build DIR] [--shots DIR] [--keep]

--shots: the finished run in the Builder, from the side and from above, and the panel.
Exit status 77 (CTest SKIP) without gmx, Xvfb or the built binaries.
"""
import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import time

import onejob
from onejob import REPO, calcDir, check, finish, harness, say, stored

LIPIDS, WATERS = 36, 360
BEADS = 12 * LIPIDS + WATERS
STEPS, EVERY = 50000, 5000
#  Half of sigma of the self interaction, in Angstrom.
RADII = {"W": 2.35, "Q1": 2.35, "SN4a": 2.05, "SC1": 2.05}


def bilayer(gmx, folder):
    """The input files of the run, started from the minimised structure."""
    out = open(os.path.join(os.path.dirname(folder), "bilayer.log"), "w")

    def call(*argv):
        return subprocess.run(argv, cwd=folder, stdout=out, stderr=subprocess.STDOUT).returncode == 0

    parser = os.path.join(REPO, "packs", "MARTINI", "parsers", "martini_bilayer.py")
    with out:
        good = call(sys.executable, parser, "--lipids", "POPC:%d" % (LIPIDS // 2), "--water", str(WATERS // LIPIDS),
                    "--out", ".") and \
            call(gmx, "grompp", "-f", "minimise.mdp", "-c", "conf.gro", "-p", "topol.top", "-n", "index.ndx",
                 "-o", "minimise.tpr", "-po", "out.mdp") and \
            call(gmx, "mdrun", "-nt", "2", "-pin", "off", "-deffnm", "minimise")
    if not check(good, "the bilayer was built and minimised"):
        say(open(out.name, errors="replace").read()[-2000:])
        return None
    path = os.path.join(folder, "settle.mdp")
    with open(path) as h:
        text = h.read()
    #  The box shrinks by about 5 Angstrom in this step, so that the cell of the
    #  start cannot pass for that of the end.
    for key, value in (("nsteps", STEPS), ("nstxout-compressed", EVERY), ("compressed-x-precision", 1000)):
        text, n = re.subn(r"(?m)^%s\s*=.*$" % key, "%s = %d" % (key, value), text)
        check(n == 1, "%s is set in the run input" % key)
    with open(path, "w") as h:
        h.write(text)
    return [os.path.join(folder, f) for f in ("settle.mdp", "minimise.gro", "topol.top")]


def wrappersOf(s, build):
    wrappers = os.path.join(s.state, "wrappers")
    shutil.rmtree(wrappers, ignore_errors=True)
    shutil.copytree(os.path.join(build, "wrappers"), wrappers)
    for entry in os.listdir(wrappers):
        os.chmod(os.path.join(wrappers, entry), 0o755)
    return wrappers


def fromFiles(s, env, wrappers, files):
    """New > GROMACS Calculation from Files... in the Organizer: the url, or None."""
    from gromacs_test import stop
    rc, out = s.driver("gromacsstudy", s.userUrl(), "scratch")
    if not check(rc == 0, "a project to work in", out[-1000:]):
        return None
    line = "gmxrun %s/scratch-project/ %s" % (s.userUrl().rstrip("/"), " ".join(files))
    commands, log = os.path.join(s.state, "organizer-commands"), os.path.join(s.state, "organizer.log")
    with open(commands, "w") as h:
        h.write(line + "\n")
    answer, want = "no answer", "ECCE_TEST_ORGANIZER: %s: " % line
    with open(log, "w") as out:
        org = subprocess.Popen([os.path.join(wrappers, "ecce-organizer")], env=dict(env, ECCE_TEST_ORGANIZER=commands),
                               cwd=os.path.join(s.home, "bin"), stdout=out, stderr=subprocess.STDOUT,
                               start_new_session=True)
        try:
            end = time.time() + 120
            while time.time() < end and answer == "no answer" and org.poll() is None:
                time.sleep(0.5)
                with open(log, errors="replace") as h:
                    answer = next((t[len(want):].strip() for t in h if t.startswith(want)), answer)
        finally:
            stop(org)
    if not check(answer.startswith("ok "), "the calculation was made from the files", answer):
        return None
    return answer.split()[1].rstrip("/") + "/"


def launched(s, url):
    rc, out = s.driver("mdsetup", url, "localhost", os.path.join(s.state, "run"), s.user())
    check(rc == 0, "launch settings stored", out[-1000:])
    rc, out = s.launch(url)
    if not check(rc == 0, "Launch ran to the end", out[-2000:]):
        return False
    state = s.waitState(url, seconds=300)
    if not check(state == "completed", "reached completed (last: %s)" % state):
        say(s.driver("reason", url)[1])
        return False
    time.sleep(2)
    return True


def structureOf(text):
    """{keyword: rows of words below it} and {keyword: number} of chemsys.mvm text."""
    rows, counts, key = {}, {}, None
    for line in text.splitlines():
        m = re.match(r"\s*([a-z_]+):\s*(.*)$", line)
        if m:
            key = m.group(1)
            rows[key] = []
            if m.group(2).strip().isdigit():
                counts[key] = int(m.group(2))
        elif key and line.strip():
            rows[key].append(line.split())
    return rows, counts


def steps(url, key):
    return [[float(v) for v in body.split()]
            for body in re.findall(r"<step\b[^>]*>([^<]*)</step>", stored(url, key))]


def apart(a, b, box):
    """The largest difference of two coordinate lists, in one component, in a rectangular box."""
    worst = 0.0
    for i, (x, y) in enumerate(zip(a, b)):
        d = x - y
        worst = max(worst, abs(d - box[i % 3] * round(d / box[i % 3])))
    return worst


def verify(s, url):
    say("--- the frames")
    props = s.props("file://" + calcDir(url))
    say("  properties: " + " ".join(props))
    check("BEADTRACE" in props and "GEOMTRACE" not in props, "the frames are of beads, not of atoms")
    frames, cells = steps(url, "BEADTRACE"), steps(url, "LATTICEVEC")
    check(len(frames) == STEPS // EVERY + 1 and {len(f) for f in frames} == {3 * BEADS},
          "%d frames of %d beads" % (STEPS // EVERY + 1, BEADS), (len(frames), {len(f) for f in frames}))
    check(len(cells) == len(frames) and {len(c) for c in cells} == {9}, "a box with each frame", len(cells))
    check('units="Angstrom"' in stored(url, "BEADTRACE"), "in Angstrom", stored(url, "BEADTRACE")[:300])

    say("--- the structure")
    rc, text = s.driver("structure", url)
    if not check(rc == 0, "ECCE has a structure for the run", text[-1000:]):
        return
    rows, counts = structureOf(text)
    types = {w[3]: float(w[0]) for w in rows.get("bead_types", []) if len(w) > 3}
    numbers = [int(w[0]) for w in rows.get("bead_list", [])]
    check(counts.get("num_atoms") == BEADS and len(numbers) == BEADS and 0 not in numbers,
          "%d beads, each with a type" % BEADS, (counts, len(numbers)))
    check("length_unit" not in rows, "the lengths are in Angstrom")
    bonds = {tuple(sorted((int(w[0]), int(w[1])))) for w in rows.get("bond_list", [])}
    #  12 a lipid, as its ester beads are in a ring; none in water.
    check(len(bonds) == 12 * LIPIDS and (1, 2) in bonds and all(j <= 12 * LIPIDS for _, j in bonds),
          "the bonds of the lipids, choline to phosphate among them", len(bonds))
    for name, radius in RADII.items():
        check(abs(types.get(name, 0) - radius) < 0.005, "%s has a radius of %.2f Angstrom" % (name, radius), types)
    names = list(types)
    if numbers and max(numbers) <= len(names):
        found = [names[n - 1] for n in numbers]
        check(found[:3] == ["Q1", "Q5", "SN4a"] and found.count("W") == WATERS and found[-1] == "W",
              "the types are on the right beads", found[:12])

    say("--- the last frame")
    atoms = [float(x) for w in rows.get("atom_list", []) for x in w[1:4]]
    cell = [float(x) for w in rows.get("lattice_vectors", []) for x in w]
    if not check(frames and cells and len(atoms) == len(frames[-1]) and len(cell) == 9, "both can be compared"):
        return
    box = cells[-1][0::4]
    check(apart(cells[0], cells[-1], [1e9] * 3) > 2, "the box changed in the run", (cells[0], cells[-1]))
    check(apart(atoms, frames[0], box) > 2, "the structure is not that of the start")
    worst = apart(atoms, frames[-1], box)
    check(worst < 0.02, "it has the coordinates of the last frame, but for whole cells", "%.3f Angstrom apart" % worst)
    worst = apart(cell, cells[-1], [1e9] * 3)
    check(worst < 0.02, "it has the cell of the last frame", "%s, not %s" % (cell[0::4], box))
    long = [max(abs(atoms[3 * i - 3 + k] - atoms[3 * j - 3 + k]) for k in range(3)) for i, j in bonds]
    check(long and max(long) < 7, "no bond crosses the cell", "%.1f Angstrom" % max(long or [0]))


def curves(path):
    """[(name, [(x, y)])] of a gmxa dump."""
    with open(path, encoding="utf-8") as h:
        parts = [l.rstrip("\n").split("|", 1) for l in h if "|" in l]
    return [(name, [tuple(map(float, p.split())) for p in points.split(";") if p]) for name, points in parts]


def panel(s, display, env, wrappers, url, shots):
    say("--- MD Analysis: area per lipid and thickness")
    import builder_overlay_test as bo
    area, thick, out = (os.path.join(s.state, "membrane-" + n) for n in ("area.txt", "thickness.txt", "panel.csv"))
    r = subprocess.run([sys.executable, os.path.join(s.home, "bin", "ecce-gmxanalysis"), calcDir(url), "membrane",
                        "--begin", "40", "--json"], env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    said = json.loads(r.stdout.decode("utf-8") or "{}")
    if not check("series" in said, "ecce-gmxanalysis membrane ran", said.get("error", r.stderr.decode("utf-8", "replace")[-500:])):
        return
    png = os.path.join(s.state, "png")
    os.makedirs(png, exist_ok=True)
    text, _ = bo.runScript(s, display, env, wrappers, ["-context", url], [
        "wait 2000", "gmxa wait", "gmxa set rmax 1.0", "gmxa analysis membrane", "gmxa state", "gmxa run",
        "gmxa state", "gmxa set begin 0.04", "gmxa run", "gmxa dump " + area, "gmxa csv " + out, "gmxa state", "shot area",
        "gmxa set plot thickness", "gmxa dump " + thick, "shot thickness",
        "gmxa analysis rdf", "gmxa state", "shot rdf-again", "quit"], png, "membrane",
        {"ECCE_PANEL_MODE": "classic", "ECCE_OPEN_PANEL": "MD Analysis", "ECCE_OPEN_PANEL_SIZE": "760x700"})
    if shots:
        os.makedirs(shots, exist_ok=True)
        for name in os.listdir(png):
            shutil.copy(os.path.join(png, name), shots)
    bad = [l for l in text.splitlines() if l.startswith("ECCE_BUILDER_SCRIPT: gmxa") and not l.endswith(": ok")]
    states = [l for l in text.splitlines() if l.startswith("BUILDER: gmxa ")]
    if not check(not bad and len(states) == 4, "the script of the panel", bad or text[-1500:]):
        return
    check("analysis=membrane" in states[0], "the pack's analysis is in the list", states[0][:200])
    check("area per lipid: average" in states[1] and "are left out" in states[1], "it runs with nothing typed", states[1][-600:])
    check("the first 0.04 ns are left out" in states[2], "the field is in ns", states[2][-600:])
    for path, plot in ((area, said["plots"][0]), (thick, said["plots"][1])):
        want = [(said["series"][k]["name"], list(zip(said["x"]["values"], said["series"][k]["values"]))) for k in plot["series"]]
        got = curves(path) if os.path.exists(path) else []
        same = [n for n, _ in got] == [n for n, _ in want] and all(
            len(a) == len(b) and all(abs(u - v) < 1e-5 for p, q in zip(a, b) for u, v in zip(p, q))
            for (_, a), (_, b) in zip(got, want))
        check(same, "the plot '%s' has the curves printed" % plot["name"], (got[:1], want[:1]))
    with open(out, encoding="utf-8") as h:
        head = [l for l in h if not l.startswith("#")][0]
    check("area per lipid (nm" in head and "thickness (nm)" in head, "all curves are in the .csv", head)


def pictures(s, display, env, wrappers, url, shots):
    import builder_overlay_test as bo
    os.makedirs(shots, exist_ok=True)
    side, above = (os.path.join(shots, "martini-%s.png" % n) for n in ("side", "above"))
    log, _ = bo.runScript(s, display, env, wrappers, ["-context", url], [
        "wait 6000", "info", "property Geometry Trace", "wait 3000", "style CPK",
        "viewall", "wait 1000", "saveimage %s 2 white" % above, "rotatex 90", "viewall", "wait 1000",
        "saveimage %s 2 white" % side, "shot martini-window", "quit"], shots, "bilayer")
    counts = re.findall(r"BUILDER: atoms=(\d+) lattice=(\w+)", log)
    good = check(counts and set(counts) == {(str(BEADS), "yes")}, "the Builder shows the beads and the cell", counts)
    if not check(os.path.exists(side) and os.path.exists(above), "pictures in " + shots) or not good:
        say("\n".join("  | " + l for l in log.splitlines()[-30:]))


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", help="the build tree (default: $ECCE_TEST_BUILD, else build-cmake)")
    ap.add_argument("--shots", help="folder for pictures of the finished run")
    ap.add_argument("--keep", action="store_true")
    args = ap.parse_args()
    build = harness.buildtree.find(args.build)
    gmx = shutil.which("gmx")
    if not gmx:
        harness.skip("gmx is not installed")
    if not shutil.which("Xvfb"):
        harness.skip("Xvfb is not installed")
    harness.prerequisites(build, ())
    import builder_overlay_test as bo
    programs = ("organizer", "mdanalysis") + tuple(bo.GUI)
    for name in programs:
        if not os.access(harness.buildtree.exe(os.path.join(build, name)), os.X_OK):
            harness.buildtree.missing("%s is not built in %s" % (name, build))
    import xdisplay

    s = harness.Session(build, "martini", {"GROMACS": gmx}, local=True, keep=args.keep)
    try:
        for name in programs:
            harness.link(os.path.join(build, name), os.path.join(s.home, "bin", name))
        harness.link(os.path.join(REPO, "scripts", "ecce_gmxanalysis.py"), os.path.join(s.home, "bin", "ecce-gmxanalysis"))
        gateway = os.path.join(REPO, "packaging", "gateway")
        for name in os.listdir(gateway):
            if name.startswith("ecce-"):
                harness.link(os.path.join(gateway, name), os.path.join(s.home, "bin", name))
        wrappers = wrappersOf(s, build)
        s.registerMachine("localhost", "Shell", {"GROMACS": gmx})
        work = os.path.join(s.state, "inputs", "bilayer")
        shutil.rmtree(work, ignore_errors=True)
        os.makedirs(work)
        files = bilayer(gmx, work)
        if not files or not check(s.services(True), "services came up"):
            return finish()
        xdisplay.SCREEN = "1366x768x24"
        with xdisplay.Display() as display:
            env = s.env({"DISPLAY": display.name, "GTK_THEME": "Adwaita",
                         "PATH": wrappers + os.pathsep + s.env()["PATH"]})
            url = fromFiles(s, env, wrappers, files)
            if url and launched(s, url):
                verify(s, url)
                panel(s, display, env, wrappers, url, args.shots and os.path.abspath(args.shots))
                if args.shots:
                    pictures(s, display, env, wrappers, url, os.path.abspath(args.shots))
    finally:
        s.stop()
    return finish()


if __name__ == "__main__":
    sys.exit(main())
