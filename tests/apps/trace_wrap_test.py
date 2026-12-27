#!/usr/bin/env python3
"""MD frames are drawn wrapped into the cell; Show unwrapped draws them as stored.

    tests/apps/trace_wrap_test.py [--build build-cmake]

The stored ECCE-MD examples argon_gas and water_liquid are opened in the
Builder with the Geometry Trace panel.  The scene script steps to frames and
logs, with `gtcell`, how many atoms are drawn outside the cell and the
longest bond.  Wrapped (the default): no argon atom outside, no water bond
cut by a cell face.  `gtunwrapped on`: the stored positions again, atom 1
exactly as in GEOMTRACE.  The stored MSD is not touched.  Exit status 77
(skip) without Xvfb or the built binaries.
"""
import argparse
import hashlib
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
MDDIR = os.path.join(REPO, "data", "client", "examples", "genchem", "gases-liquids-solids")
CALCS = (("argon_gas", "eccemd-argon_gas/stored/argon_gas"),
         ("water_liquid", "eccemd-water_liquid/stored/water_liquid"))


def lastFrameAtom1(calc):
    """Atom 1 of the last stored frame, as GEOMTRACE holds it."""
    with open(os.path.join(calc, "Props", "GEOMTRACE")) as f:
        steps = re.findall(r"<step[^>]*>([^<]*)</step>", f.read())
    return [float(v) for v in steps[-1].split()[:3]]


def digest(path):
    with open(path, "rb") as f:
        return hashlib.sha1(f.read()).hexdigest()


def cells(text):
    out = []
    for m in re.finditer(r"GTSTRESS: cell wraps=(\d) unwrapped=(\d) atoms=(\d+) outside=(\d+) "
                         r"bonds=(\d+) longest=([\d.]+) atom1 (\S+) (\S+) (\S+)", text):
        g = m.groups()
        out.append({"wraps": int(g[0]), "unwrapped": int(g[1]), "atoms": int(g[2]),
                    "outside": int(g[3]), "bonds": int(g[4]), "longest": float(g[5]),
                    "atom1": [float(v) for v in g[6:9]]})
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", default=os.path.join(REPO, "build-cmake"))
    args = ap.parse_args()
    build = os.path.abspath(args.build)
    if not shutil.which("Xvfb", path=os.environ.get("PATH", "") + os.pathsep + "/usr/sbin"):
        harness.skip("Xvfb is not installed")
    harness.prerequisites(build, ())
    for exe in bo.GUI:
        if not os.access(os.path.join(build, exe), os.X_OK):
            harness.skip("%s is not built in %s" % (exe, build))
    import xdisplay

    s = harness.Session(build, "tracewrap", {}, local=True)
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
        xdisplay.SCREEN = "1366x768x24"
        display = xdisplay.Display().__enter__()
        env = s.env({"DISPLAY": display.name, "GTK_THEME": "Adwaita",
                     "PATH": wrappers + os.pathsep + s.env()["PATH"]})
        packs = os.path.join(build, "test-packs")
        if os.path.isdir(packs):
            env["ECCE_PACK_DIRS"] = packs
        project = os.path.join(s.localData(), "users", "local", "md")
        os.makedirs(project, exist_ok=True)
        shutil.copy(bo.PROJECT_META, os.path.join(project, ".ecce-meta"))
        for name, rel in CALCS:
            calc = os.path.join(project, name)
            shutil.copytree(os.path.join(MDDIR, rel), calc)
            msd = digest(os.path.join(calc, "Props", "MDMSD"))
            scene = os.path.join(s.state, name + ".scene")
            with open(scene, "w") as f:
                f.write("\n".join(["gtfocus", "gtframe 0", "gtcell", "gtframe last", "gtcell",
                                   "gtunwrapped on", "gtcell", "gtunwrapped off", "gtcell",
                                   "hold 1", ""]))
            text, _ = bo.runScript(
                s, display, env, wrappers, ["-context", "file://" + calc + "/"],
                ["wait 60000", "quit"], s.state, name,
                {"ECCE_OPEN_PANEL": "Geometry Trace", "ECCE_VIEWER_SCENE": scene,
                 "ECCE_VIEWER_SCENE_HOLD": "1",
                 "ECCE_VIEWER_SCENE_OUT": os.path.join(s.state, name)})
            for line in re.findall(r"GTSTRESS: cell.*|ECCE_VIEWER_SCENE.*fail.*", text):
                say("%s: %s" % (name, line))
            c = cells(text)
            if not check(len(c) == 4, "%s: four cell reports (%d)" % (name, len(c))):
                continue
            first, last, unwrapped, again = c
            check(all(x["wraps"] for x in c), "%s: the trace is wrapped by default" % name)
            check(unwrapped["unwrapped"] == 1 and again["unwrapped"] == 0,
                  "%s: the toggle switches" % name)
            stored = lastFrameAtom1(calc)
            check(all(abs(a - b) < 1e-3 for a, b in zip(unwrapped["atom1"], stored)),
                  "%s: unwrapped atom 1 %s is the stored %s" % (name, unwrapped["atom1"], stored))
            check(again["atom1"] == last["atom1"], "%s: wrapped again as before" % name)
            if name == "argon_gas":
                check(first["outside"] == 0 and last["outside"] == 0 and again["outside"] == 0,
                      "argon_gas: no atom drawn outside the cell (%d, %d, %d)"
                      % (first["outside"], last["outside"], again["outside"]))
                check(unwrapped["outside"] > 0,
                      "argon_gas: unwrapped, %d atoms lie outside" % unwrapped["outside"])
            else:
                check(last["bonds"] > 0 and last["longest"] < 1.5,
                      "water_liquid: %d bonds, none cut (longest %.2f A)"
                      % (last["bonds"], last["longest"]))
                check(last["outside"] < last["atoms"] // 10,
                      "water_liquid: molecules wrapped by their centre (%d atoms over a face)"
                      % last["outside"])
            check(digest(os.path.join(calc, "Props", "MDMSD")) == msd,
                  "%s: the stored MSD is unchanged" % name)
    finally:
        if display:
            display.__exit__(None, None, None)
        s.stop()
    failures = bo.failures
    say("FAILED: " + "; ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
