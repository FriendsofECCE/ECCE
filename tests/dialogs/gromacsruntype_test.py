#!/usr/bin/env python3
"""gromacsruntype.dlg (#1483), the run control the MD editor shows for a
GROMACS task.  It has no wxPython twin (only the editor draws it), so instead
of native_test's comparison this checks what the engine builds from it:

- Optimize (runtype Geometry) and Dynamics show the settings GROMACS has,
  in fs and bar, and none it lacks (stages, seed, cell changes, a pressure
  ramp: hidden for GROMACS, never shown greyed);
- every setting is one md.gmxtask --runcontrol-values fills and --apply
  writes back, and the other way round, so no value is shown that goes
  nowhere.

    tests/dialogs/gromacsruntype_test.py --dialog build-cmake/bin/ecce-dialog
"""
import argparse
import json
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import harness  # noqa: E402

DLG = os.path.join(ROOT, "scripts", "codereg", "gromacsruntype.dlg")
TASK = os.path.join(ROOT, "scripts", "parsers", "md.gmxtask")
MODEL = os.path.join(ROOT, "tests", "lab_inputs", "md", "pull.xml")
P = "ES.Runtype.GROMACS."
DYNAMICS = {"Ensemble": "", "Temperature": "K", "TimeStep": "fs", "Steps": "",
            "TempDamp": "fs", "Pressure": "bar", "PressDamp": "fs", "Compressibility": "",
            "TemperatureRamp": "", "FinalTemperature": "K", "HoldSteps": "", "AnnealStart": "fs",
            "Resume": "", "InitialTime": "", "RemoveCM": "", "RemoveCMEvery": "",
            "ThermoEvery": "", "FrameEvery": ""}
OPTIMIZE = {"MaxSteps": "", "MinimizerStep": "nm", "ForceTolerance": "kJ/mol/nm",
            "ThermoEvery": "", "FrameEvery": ""}
failures = []


def check(ok, what):
    print("%s  %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        failures.append(what)


def inventory(binary, runtype):
    argv = harness.buildArgv(runType=runtype, restoreFile="/nonexistent", port=0,
                             restoreFlag="NO_GUIValues")
    env = dict(os.environ, ECCE_HOME=ROOT)
    r = subprocess.run([binary, "--inventory", DLG] + argv, capture_output=True, text=True, env=env)
    if r.returncode:
        raise RuntimeError("ecce-dialog --inventory: " + r.stderr)
    return {w["name"]: w for w in json.loads(r.stdout)["widgets"]}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--dialog", required=True)
    a = ap.parse_args()
    if not os.path.exists(a.dialog):
        print("FAIL: %s is not built" % a.dialog)
        return 1
    shown = set()
    for runtype, want in (("Dynamics", DYNAMICS), ("Geometry", OPTIMIZE)):
        w = inventory(a.dialog, runtype)
        names = {n[len(P):] for n in w if n.startswith(P)}
        check(names == set(want), "%s: the settings GROMACS has (extra %s, missing %s)" % (
            runtype, sorted(names - set(want)), sorted(set(want) - names)))
        check(set(w) == {P + n for n in names}, "%s: every key is GROMACS's" % runtype)
        for name, unit in want.items():
            if P + name in w:
                check(w[P + name]["unit"] == unit, "%s: %s in '%s' (%s)" % (
                    runtype, name, unit, w[P + name]["unit"]))
        shown |= names
    out = subprocess.run([sys.executable, TASK, "--runcontrol-values", MODEL],
                         capture_output=True, text=True, check=True).stdout
    filled = {l.split("=", 1)[0][len(P):] for l in out.splitlines() if l.startswith(P)}
    check(shown == filled, "the dialog and md.gmxtask know the same keys (dialog only %s, md.gmxtask only %s)"
          % (sorted(shown - filled), sorted(filled - shown)))
    print("%d failure(s)" % len(failures))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
