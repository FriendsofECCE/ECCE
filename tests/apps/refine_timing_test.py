#!/usr/bin/env python3
"""Builder: how long Clean and Refine (#1616) take, by molecule size.

    tests/apps/refine_timing_test.py [--build DIR] [--se ECCE-SE] [--repeats N] [--keep]
A measurement, not a check: one headless Builder (ECCE_BUILDER_SCRIPT) imports
four Structure Library molecules of about 10, 25, 50 and 100 atoms, and from
the same start structure runs Clean (UFF) and Refine (GFN2-xTB through
ECCE-SE) N times each, undoing after each. The Builder prints the seconds
(`cleantime`, `refinetime`: from the press to the structure shown). One line
per molecule:
    TIMING <name> <atoms> clean <median s> refine <median s> (min/max ...)
It fails only when a command did not complete (no Refine result, wrong atom
count, the Builder did not finish). Exit status 77 (skip) without Xvfb, the
built Builder or ecce-se. ctest labels manual;long: normal runs leave it out.
"""
import argparse
import os
import re
import shutil
import statistics
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tests", "launch"))

import builder_overlay_test as bo  # noqa: E402
import builder_refine_test as br  # noqa: E402
import harness  # noqa: E402
from harness import say  # noqa: E402

LIB = os.path.join(REPO, "data", "client", "StructureLibrary")
#  name, formula, atoms, file in the Structure Library (no open bonds).
MOLECULES = [
    ("acetone", "C3H6O", 10,
     "Small_organic_molecules/Alcohols_ethers_carbonyls_and_acids/Acetone.mvm"),
    ("caffeine", "C8H10N4O2", 24,
     "Natural_products_and_drugs/Alkaloids/Caffeine.mvm"),
    ("testosterone", "C19H28O2", 49,
     "Natural_products_and_drugs/Steroids_and_hormones/Testosterone.mvm"),
    ("vitamin_K2", "C41H56O2", 99,
     "Natural_products_and_drugs/Vitamins/Vitamin_K2.mvm"),
]
DEADLINE = 45 * 60


def script(repeats):
    lines = ["wait 3000"]
    for name, _f, _n, rel in MOLECULES:
        lines += ["import " + os.path.join(LIB, rel), "wait 1000", "drawn"]
        for _ in range(repeats):
            lines += ["clean", "undo", "wait 300", "refine", "undo", "wait 300"]
        lines += ["undo", "wait 1000", "drawn"]
    return lines + ["quit"]


def runBuilder(s, env, wrappers, lines):
    work = os.path.join(s.state, "timing")
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    path = os.path.join(work, "script")
    with open(path, "w") as handle:
        handle.write("\n".join(lines) + "\n")
    log = os.path.join(work, "builder.log")
    proc = subprocess.Popen([os.path.join(wrappers, "ecce-builder")],
                            env=dict(env, ECCE_BUILDER_SCRIPT=path),
                            cwd=os.path.join(s.home, "bin"),
                            stdout=open(log, "w"), stderr=subprocess.STDOUT,
                            start_new_session=True)
    deadline = time.time() + DEADLINE
    try:
        while proc.poll() is None and time.time() < deadline:
            with open(log, errors="replace") as handle:
                if "ECCE_BUILDER_SCRIPT: quit" in handle.read():
                    break
            time.sleep(1)
        time.sleep(2)
    finally:
        bo.stop(proc)
    with open(log, errors="replace") as handle:
        return handle.read()


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", default=os.path.join(REPO, "build-cmake"))
    ap.add_argument("--se", help="the ecce-se program")
    ap.add_argument("--repeats", type=int, default=3)
    ap.add_argument("--keep", action="store_true")
    args = ap.parse_args()
    build = os.path.abspath(args.build)
    if not shutil.which("Xvfb"):
        harness.skip("Xvfb is not installed")
    harness.prerequisites(build, ())
    if not os.access(os.path.join(build, "builder"), os.X_OK):
        harness.skip("builder is not built in %s" % build)
    se = br.findSe(build, args.se)
    if not se:
        harness.skip("ecce-se is not built in %s" % build)
    import xdisplay

    s = harness.Session(build, "refinetiming", {}, local=True, keep=args.keep)
    for exe in bo.GUI:
        harness.link(os.path.join(build, exe), os.path.join(s.home, "bin", exe))
    harness.link(se, os.path.join(s.home, "bin", "ecce-se"))
    wrappers = os.path.join(s.state, "wrappers")
    shutil.rmtree(wrappers, ignore_errors=True)
    shutil.copytree(os.path.join(build, "wrappers"), wrappers)
    for entry in os.listdir(wrappers):
        os.chmod(os.path.join(wrappers, entry), 0o755)
    errors = []
    display = None
    try:
        if not s.services(True):
            say("FAILED: services did not come up")
            return 1
        xdisplay.SCREEN = "1366x768x24"
        display = xdisplay.Display().__enter__()
        env = s.env({"DISPLAY": display.name, "GTK_THEME": "Adwaita",
                     "PATH": wrappers + os.pathsep + s.env()["PATH"]})
        started = time.time()
        text = runBuilder(s, env, wrappers, script(args.repeats))
        say("Builder session: %.0f s" % (time.time() - started))
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()

    # The log, cut at each import: one part per molecule.
    parts = re.split(r"ECCE_BUILDER_SCRIPT: import ", text)[1:]
    if len(parts) != len(MOLECULES):
        errors.append("%d of %d imports ran" % (len(parts), len(MOLECULES)))
    say("molecule formula atoms  clean median (min-max) s  refine median (min-max) s  steps")
    for (name, formula, atoms, _rel), part in zip(MOLECULES, parts):
        drawn = [int(n) for n in re.findall(r"BUILDER: drawn.* total=\d+ of (\d+)", part)]
        if not drawn or drawn[0] != atoms:
            errors.append("%s: %s atoms after the import, not %d" % (name, drawn[:1], atoms))
        clean = [float(v) for v in re.findall(r"BUILDER: cleantime (\S+)", part)]
        refine = [(float(t), int(n)) for t, n in
                  re.findall(r"BUILDER: refinetime (\S+) steps=(\d+)", part)]
        outcomes = re.findall(r"BUILDER: refine (\w+)(.*)", part)
        bad = [o for o in outcomes if o[0] != "applied"]
        if bad or len(outcomes) != args.repeats:
            errors.append("%s: refine outcomes %s" % (name, outcomes))
        if len(clean) != args.repeats or len(refine) != args.repeats:
            errors.append("%s: %d clean and %d refine times, not %d"
                          % (name, len(clean), len(refine), args.repeats))
        if not clean or not refine:
            continue
        rt = [t for t, _n in refine]
        say("TIMING %s %d clean %.3f refine %.3f  (clean min %.3f max %.3f, "
            "refine min %.3f max %.3f, %s, steps %s)"
            % (name, atoms, statistics.median(clean), statistics.median(rt),
               min(clean), max(clean), min(rt), max(rt), formula,
               ",".join(str(n) for _t, n in refine)))
    if errors:
        say("\n".join("      | " + l for l in text.splitlines()[-40:]))
        say("FAILED: " + "; ".join(errors))
        return 1
    say("PASSED")
    return 0


if __name__ == "__main__":
    sys.exit(main())
