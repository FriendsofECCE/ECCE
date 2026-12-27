#!/usr/bin/env python3
"""qm_single_precision (#1544): the fitted exchange in single precision while the
SCF and the coupled-perturbed equations iterate changes no result, on the
processor and with the kernels of the card run by the processor.

    single_precision_test.py ECCE_QM_EXE
"""
import os, re, subprocess, sys, tempfile

METHANOL = [("C", -0.0466, 0.6625, 0), ("O", -0.0466, -0.7581, 0), ("H", 0.8781, -1.0620, 0),
            ("H", -1.0866, 0.9760, 0), ("H", 0.4375, 1.0708, 0.8922), ("H", 0.4375, 1.0708, -0.8922)]
fails = 0


def run(exe, runtype, mult, env):
    with tempfile.TemporaryDirectory() as d:
        deck = os.path.join(d, "a.qm")
        with open(deck, "w") as f:
            f.write("charge %d\nmultiplicity %d\nmethod b3lyp\nbasis def2-SVP\nruntype %s\ndensity_fitting true\ngeometry\n" % (mult - 1, mult, runtype))
            f.write("".join("%s %.6f %.6f %.6f\n" % a for a in METHANOL) + "end\n")
        clean = {k: v for k, v in os.environ.items() if k not in ("ECCE_QM_DOUBLE", "ECCE_QM_CARD")}
        p = subprocess.run([exe, "-v", deck], capture_output=True, text=True, env=dict(clean, **env))
    if p.returncode:
        sys.exit("ecce-qm failed: " + p.stderr[-500:])
    block = re.search(r"begin (?:frequencies|vibrations|normal_modes).*?\n(.*?)end ", p.stdout, re.S)
    return (float(re.search(r"^energy_total (\S+)", p.stdout, re.M).group(1)),
            [float(l.split()[1]) for l in block.group(1).splitlines() if l[:1] != "#"] if block else [],
            len(re.findall(r"^progress scf cycle", p.stdout, re.M)), "fitted exchange on" in p.stderr)


for runtype, mult in (("freq", 1), ("freq", 2)):
    want = run(sys.argv[1], runtype, mult, {"ECCE_QM_DOUBLE": "1"})
    for name, env in (("single", {}), ("kernels of the card", {"ECCE_QM_CARD": "host"})):
        got = run(sys.argv[1], runtype, mult, env)
        dE = abs(got[0] - want[0])
        dw = max(abs(a - b) for a, b in zip(got[1], want[1])) if got[1] and len(got[1]) == len(want[1]) else 1e9
        ok = dE < 1e-9 and dw < 0.05 and got[2] <= want[2] + 2 and got[3] == ("ECCE_QM_CARD" in env)
        fails += not ok
        print("%s multiplicity %d, %s: dE %.1e hartree, dw %.1e cm-1, %d and %d cycles" % ("ok  " if ok else "FAIL", mult, name, dE, dw, want[2], got[2]))
sys.exit(fails > 0)
