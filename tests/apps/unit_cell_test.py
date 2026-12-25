#!/usr/bin/env python3
"""The Unit Cell panel and the stress of each step, on real outputs (#702).

    tests/apps/unit_cell_test.py [--build build-cmake] [--png DIR]

A silicon cell relaxation (primitive cell) and the sodium chloride example are
imported through the Organizer; the Builder script sets the reference: a step,
a CIF file, typed values, the other calculation.  Numbers are compared with a
hand calculation.  Exit status 77 (skip) without Xvfb or the built binaries.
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
import packing_cells_test as pack  # noqa: E402
from harness import say  # noqa: E402

CIF = os.path.join(REPO, "tests", "fixtures", "cif")
SI = os.path.join(REPO, "tests", "parsers", "fixtures", "qe", "si_vcrelax.pwout")
NACL = os.path.join(pack.PK, "qe-nacl", "nacl.pwout")


def row(text, name):
    """The numbers of one line of the comparison."""
    lines = text.splitlines() + [""]
    for line, after in zip(lines, lines[1:]):
        if line.startswith(name):       # a long name has its numbers below it
            return [float(x) for x in re.findall(r"[-+]?\d+\.\d+", line) or
                    re.findall(r"[-+]?\d+\.\d+", after)]
    return []


def close(got, want, tol):
    return len(got) == len(want) and all(abs(g - w) <= tol for g, w in zip(got, want))


def launched(url):
    """A copy of the imported relaxation as a run started in ECCE has it: the
    state Complete, and the start cell (35.152 A^3) as its structure."""
    src = url.replace("file://", "").rstrip("/")
    new = src + "_run"
    shutil.copytree(src, new, symlinks=True)
    meta = os.path.join(new, ".ecce-meta")
    with open(meta) as handle:
        text = handle.read()
    text, states = re.subn(r"(?m)(:state\s+)Loaded$", r"\1Complete", text)
    with open(meta, "w") as handle:
        handle.write(text)
    mvm = os.path.join(new, "Parameters", "chemsys.mvm")
    with open(mvm) as handle:
        lines = handle.read().split("\n")
    at = [i for i, line in enumerate(lines) if line.startswith("lattice_vectors:")]
    if states != 1 or len(at) != 1:
        return None
    scale = (35.152 / 41.36388) ** (1 / 3)
    for i in range(at[0] + 1, at[0] + 4):
        lines[i] = " ".join("%.8f" % (scale * float(x)) for x in lines[i].split())
    with open(mvm, "w") as handle:
        handle.write("\n".join(lines))
    return "file://" + new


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
    for exe in pack.GUI:
        if not os.access(os.path.join(build, exe), os.X_OK):
            harness.skip("%s is not built in %s" % (exe, build))
    import xdisplay

    s = harness.Session(build, "unit-cell", {}, local=True, keep=args.keep)
    png = args.png or os.path.join(s.state, "png")
    os.makedirs(png, exist_ok=True)
    for exe in pack.GUI:
        harness.link(os.path.join(build, exe), os.path.join(s.home, "bin", exe))
    wrappers = os.path.join(s.state, "wrappers")
    shutil.rmtree(wrappers, ignore_errors=True)
    shutil.copytree(os.path.join(build, "wrappers"), wrappers)
    for entry in os.listdir(wrappers):
        os.chmod(os.path.join(wrappers, entry), 0o755)

    display = None
    try:
        if not s.services(True):
            bo.check(False, "services came up")
            return 1
        xdisplay.SCREEN = "1366x768x24"
        display = xdisplay.Display().__enter__()
        env = s.env({"DISPLAY": display.name, "GTK_THEME": "Adwaita",
                     "PATH": wrappers + os.pathsep + s.env()["PATH"]})
        si = pack.importExample(s, env, wrappers, SI)
        nacl = pack.importExample(s, env, wrappers, NACL)
        if not bo.check(si and nacl, "imported: %s %s" % (si, nacl)):
            return 1
        lines = ["wait 4000", "background 1 1 1", "list Unit Cell", "wait 1500",
                 "unitcell", "unitcell step=0",
                 "unitcell cif=" + os.path.join(CIF, "si.cif"), "wait 500", "shot unitcell",
                 "unitcell cell=5.4309 zref=8", "unitcell calc=" + nacl,
                 "list Geometry Step Plots", "wait 1500", "stepseries Pressure from the Stress Tensor", "wait 500",
                 "shot stress"]
        log, _shots = bo.runScript(s, display, env, wrappers, ["-context", si],
                                   lines + ["quit"], png, "si")
        said = re.findall(r"BUILDER: unitcell\n(.*?)unitcell end", log, re.S)
        if not bo.check(len(said) == 5, "five answers: %d" % len(said)):
            say(log[-3000:])
            return 1
        bo.check(all(len(line) <= 47 for text in said[:4] for line in text.splitlines()
                     if not re.match(r"Step|\d", line)), "the comparison fits the panel")
        said = [re.sub(r"(?<=[a-z,]) *\n(?=[a-z])", " ", text) for text in said]
        first, imported, cif, typed, other = said
        # Volumes from the output: 237.2175 bohr^3 at the start, 38.82019 A^3 in
        # step 1 and 41.36388 A^3 at the end, 2 atoms.
        bo.check("Si, Z = 2" in first and close(row(first, "Volume ("),
                 [41.364, 38.820, 2.544, 6.55], 0.006), "against step 1")
        # The importer stores the last structure: no comparison with itself.
        bo.check("input structure is not stored" in imported and
                 "Final cell against" not in imported,
                 "an imported output has no input structure to compare with")
        run = launched(si)
        if bo.check(run is not None, "a copy as a run started in ECCE"):
            text, _shots = bo.runScript(
                s, display, env, wrappers, ["-context", run],
                ["wait 4000", "list Unit Cell", "wait 1500", "unitcell step=0", "quit"], png, "run")
            m = re.search(r"BUILDER: unitcell\n(.*?)unitcell end", text, re.S)
            start = row(m.group(1), "Volume (") if m else []
            bo.check(close(start, [41.364, 35.152, 6.212, 17.67], 0.02),
                     "against the input structure: %s" % start)
        # Edge of the cubic cell: (4 * 41.36388)^(1/3) = 5.4898; CIF 5.4309.
        bo.check(close(row(cif, "a ("), [5.4898, 5.4309, 0.0589, 1.08], 0.011) and
                 "4 times as large" in cif, "primitive cell against the cubic CIF")
        bo.check(close(row(cif, "Volume per"), [20.682, 20.023, 0.659, 3.29], 0.011),
                 "volume per formula unit")
        bo.check(close(row(typed, "a ("), row(cif, "a ("), 1e-9), "typed values")
        bo.check("another substance" in other, "NaCl as the reference is refused")
        bo.check(re.search(r"^5 +-0\.035 +-0\.35( +0\.035){3} ", cif, re.M) is not None,
                 "stress of step 5: 0.035 GPa of tension, p = -0.35 kbar")
        bo.check(log.count("stepseries") > 0 and "FAIL" not in log, "the pressure of the stress tensor is in the step plots")
        # -22.82437805 Ry / 2 / 2 atoms
        bo.check("-5.706095 Hartree" in cif, "energy per formula unit")
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()
    say("FAILED: " + "; ".join(bo.failures) if bo.failures else "PASSED")
    return 1 if bo.failures else 0


if __name__ == "__main__":
    sys.exit(main())
