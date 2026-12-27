#!/usr/bin/env python3
"""Vibrational Frequencies opens on the Table without intensities (#1558).

    tests/apps/vib_opens_on_table_test.py [--build build-cmake] [--png DIR]

Li2 of the General Chemistry diatomics has infrared intensities that are all
zero (its stretch does not change the dipole moment): the panel opens on the
Table, where the wavenumber is.  Water (tests/ecceqm/fixtures/h2o-vibration)
has nonzero intensities and still opens on the Spectrum.  The Builder's
"vibstate" scene hook prints the view shown.

Exit status 77 (skip) without Xvfb, ImageMagick or the built binaries.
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
import vib_autoplay_builder_test as vt  # noqa: E402
from harness import say  # noqa: E402

LI2 = os.path.join(REPO, "data", "client", "examples", "genchem",
                   "molecular-orbitals-of-diatomics", "ecceqm-Li2", "stored", "Li2")
WATER = os.path.join(REPO, "tests", "ecceqm", "fixtures", "h2o-vibration")
CASES = (("Li2", LI2, "table"), ("water", WATER, "spectrum"))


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
    s = harness.Session(build, "vibtable", {}, local=True, keep=args.keep)
    png = args.png or os.path.join(s.state, "png")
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
            bo.check(False, "services came up")
            return 1
        xdisplay.SCREEN = "1500x950x24"
        display = xdisplay.Display().__enter__()
        env = s.env({"DISPLAY": display.name, "GTK_THEME": "Adwaita",
                     "PATH": wrappers + os.pathsep + s.env()["PATH"]})
        project = os.path.join(s.localData(), "users", "local", "vib")
        os.makedirs(project, exist_ok=True)
        shutil.copy(bo.PROJECT_META, os.path.join(project, ".ecce-meta"))
        for name, source, want in CASES:
            calc = os.path.join(project, name)
            shutil.copytree(source, calc, symlinks=True)
            log = vt.runScript(s, dict(env, ECCE_OPEN_PANEL="Vibrational Frequencies"),
                               wrappers, "file://" + calc + "/", name,
                               ["vibstate", "xshot " + os.path.join(png, name + ".png")], png)
            m = re.search(r"VIBSTATE: .* view=(\w+)", log)
            got = m.group(1) if m else None
            bo.check(got == want, "%s opens on the %s (got %s)" % (name, want, got))
            if got != want:
                say(log[-1500:])
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()
    failures = bo.failures
    say("FAILED: " + "; ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
