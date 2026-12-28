#!/usr/bin/env python3
"""The GROMACS run control in the shared MD dialog (#1483) is a view of the
task model: md.gmxtask --runcontrol-values shows a model in the dialog's keys
(fs, bar), --apply writes them back (ps, Pa).  Every stored GROMACS model
here must give the same .mdp after the round trip with EVERY key written
back: byte for byte, or, where only a unit conversion touched a number, the
same number (reported).

The models: the MD lab's (tests/lab_inputs/md: minimisation, NPT, the pull
run and both umbrella-window tasks), the stored umbrella optimisation, and
variants of the lab's pull run and minimisation for each run-control value
the old Dynamics/Optimize/Files tabs had.  The shipped GROMACS examples hold
.mdp files only, no model.

    tests/gromacs_md/runcontrol_identity_test.py [-v]     needs python3 only
"""
import glob
import os
import re
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
TASK = os.path.join(ROOT, "scripts", "parsers", "md.gmxtask")
RC = "ES.Runtype.GROMACS."
verbose = "-v" in sys.argv
failures = []


def check(ok, what):
    if not ok:
        failures.append(what)
    if verbose or not ok:
        print("%s  %s" % ("ok  " if ok else "FAIL", what))


def mdp(xml):
    r = subprocess.run([sys.executable, TASK], input=xml, capture_output=True)
    if r.returncode:
        raise RuntimeError("md.gmxtask: " + r.stderr.decode(errors="replace"))
    return r.stdout


def values(xml, work):
    path = os.path.join(work, "model.xml")
    with open(path, "wb") as f:
        f.write(xml)
    out = subprocess.run([sys.executable, TASK, "--runcontrol-values", path],
                         capture_output=True, check=True).stdout.decode()
    return dict(l.split("=", 1) for l in out.splitlines() if "=" in l)


def apply(xml, changed, work):
    path, vals, out = (os.path.join(work, n) for n in ("model.xml", "values", "out.xml"))
    with open(path, "wb") as f:
        f.write(xml)
    with open(vals, "w") as f:
        f.write("".join("%s=%s\n" % kv for kv in changed.items()))
    subprocess.run([sys.executable, TASK, "--apply", path, vals, out], check=True)
    with open(out, "rb") as f:
        return f.read()


def numbers(text):
    try:
        return [float(w) for w in text.split()]
    except ValueError:
        return None


def same(a, b, name):
    """Identical bytes, or lines whose values are the same numbers."""
    if a == b:
        check(True, "%s: identical .mdp" % name)
        return
    la, lb = a.decode().splitlines(), b.decode().splitlines()
    if len(la) != len(lb):
        check(False, "%s: %d lines before, %d after" % (name, len(la), len(lb)))
        return
    for x, y in zip(la, lb):
        if x == y:
            continue
        kx, _, vx = x.partition("=")
        ky, _, vy = y.partition("=")
        nx, ny = numbers(vx.split(";")[0]), numbers(vy.split(";")[0])
        ok = kx == ky and nx is not None and nx == ny
        check(ok, "%s: '%s' -> '%s'%s" % (name, x.strip(), y.strip(),
                                         " (same number)" if ok else ""))


def tag(xml, section, name, value):
    """xml with <name> in <section> set to value (added when missing)."""
    text = xml.decode()
    pat = r"(<%s>.*?)(\s*<%s>[^<]*</%s>)" % (section, name, name)
    line = "\n    <%s> %s</%s>" % (name, value, name)
    if re.search(pat, text, re.S):
        text = re.sub(pat, lambda m: m.group(1) + line, text, count=1, flags=re.S)
    else:
        text = text.replace("</%s>" % section, line.lstrip("\n") + "\n  </%s>" % section, 1)
    return text.encode()


def lab(name):
    with open(os.path.join(ROOT, "tests", "lab_inputs", "md", name + ".xml"), "rb") as f:
        return f.read()


def variants():
    pull, mini = lab("pull"), lab("minimise")
    d = lambda x, *kv: [x := tag(x, "Dynamics", k, v) for k, v in zip(kv[::2], kv[1::2])][-1]
    f = lambda x, *kv: [x := tag(x, "Files", k, v) for k, v in zip(kv[::2], kv[1::2])][-1]
    o = lambda x, *kv: [x := tag(x, "Optimize", k, v) for k, v in zip(kv[::2], kv[1::2])][-1]
    yield "pull NVE", d(pull, "UseNVT", "0", "UseNPT", "0")
    yield "pull NVT", d(pull, "UseNPT", "0")
    yield "pull time step 2.5 fs", d(pull, "TimeStep", "0.0025")
    yield "pull 4 ps barostat, 0.5 ps thermostat", d(pull, "NPTRxTime", "4", "SolventRxTime", "0.5")
    yield "pull 2 bar", d(pull, "NPTPressure", "200000")
    yield "pull 1 atm written out", d(pull, "NPTPressure", "1.01325e+05")
    yield "pull compressibility", d(pull, "Compressibility", "4.5e-10")
    yield "pull equilibration + data steps", d(pull, "EquilibrationSteps", "1000", "DataSteps", "5000")
    yield "pull start time", d(pull, "InitialTime", "12.5")
    yield "pull no resume, no COM removal", d(pull, "ResumeOpt", "0", "RemoveCM", "0")
    yield "pull COM removal every 100", d(pull, "RemoveCMFreq", "100")
    yield "pull 280 K", d(pull, "NVTTemperature", "280")
    yield "pull annealing to the end", d(pull, "UseAnnealing", "1", "FinalAnnealTemp", "350",
                                         "InitAnnealTime", "0", "FinalAnnealTime", "500")
    yield "pull annealing 10 to 400 ps", d(pull, "UseAnnealing", "1", "FinalAnnealTemp", "330",
                                           "InitAnnealTime", "10", "FinalAnnealTime", "400")
    yield "pull energies every 50, no trajectory", f(pull, "PrintMD", "1", "PrintMDFreq", "50",
                                                     "WriteTrajectory", "0")
    yield "pull frames every 2500", f(pull, "CoordinatesSoluteFreq", "2500")
    yield "minimise 2000 steps, 0.05 nm, 500", o(mini, "SDMaxIterations", "2000",
                                                 "SDInitialStepSize", "0.05", "SDTolerance", "500")
    yield "minimise defaults", re.sub(rb"\s*<Optimize>.*?</Optimize>", b"", mini, flags=re.S)


def main():
    models = [(os.path.relpath(p, ROOT), open(p, "rb").read()) for p in
              sorted(glob.glob(os.path.join(ROOT, "tests", "lab_inputs", "md", "*.xml"))) +
              [os.path.join(ROOT, "tests", "parsers", "fixtures", "mdmisc",
                            "gromacs-umbrella-optimize.xml")]]
    models += list(variants())
    with tempfile.TemporaryDirectory(prefix="rcident.") as work:
        for name, xml in models:
            before = mdp(xml)
            v = values(xml, work)
            check(set(v) >= {RC + k for k in ("Ensemble", "TimeStep", "Steps", "Temperature",
                                               "Pressure", "ThermoEvery", "FrameEvery")},
                  "%s: the dialog's keys" % name)
            same(before, mdp(apply(xml, v, work)), name + ", every key written back")
            # What the editor writes: only a changed key.  Each one alone.
            for key in sorted(v):
                after = mdp(apply(xml, {key: v[key]}, work))
                if after != before:
                    same(before, after, "%s, %s alone" % (name, key[len(RC):]))
        # The units the dialog shows.
        v = values(lab("pull"), work)
        check(v[RC + "TimeStep"] == "2" and v[RC + "Pressure"] == "1.01325" and
              v[RC + "PressDamp"] == "500" and v[RC + "TempDamp"] == "100",
              "pull run in fs and bar: 2 fs, 1.01325 bar, 500 fs, 100 fs (%s)" %
              ", ".join(v[RC + k] for k in ("TimeStep", "Pressure", "PressDamp", "TempDamp")))
        # A change goes to the model in its units, and the ramp follows the run.
        xml = apply(lab("pull"), {RC + "TimeStep": "1", RC + "Pressure": "2",
                                  RC + "TemperatureRamp": "1", RC + "HoldSteps": "50000"}, work)
        k = dict(re.findall(r"^\s*(\S+)\s*=\s*(.*?)\s*$", mdp(xml).decode(), re.M))
        check(k.get("dt") == "0.001" and k.get("ref-p", "").split()[:1] == ["2"],
              "1 fs and 2 bar reach the .mdp as dt 0.001, ref-p 2 (%s, %s)" % (k.get("dt"), k.get("ref-p")))
        check(k.get("annealing-time", "").split()[:2] == ["0", "200"],
              "ramp over 250000 - 50000 steps of 1 fs ends at 200 ps (%s)" % k.get("annealing-time"))
    print("%d failure(s)" % len(failures))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
