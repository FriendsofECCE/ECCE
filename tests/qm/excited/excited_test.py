#!/usr/bin/env python3
"""qm_excited: ecce-qm's excited states (CIS, TDA, TD-HF, TD-DFT) against ORCA 6.1.1
(oracle.json, made by gen_oracle.py from the decks in orca/).

    excited_test.py ECCE_QM_EXE [--table] [--filter REGEX]
"""
import os, re, subprocess, sys, tempfile
import json

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from cases import CASES, MOLECULES, options

ENV = dict(os.environ)
ENV.setdefault("ECCE_BASIS_DIR", os.path.join(HERE, "..", "..", "..", "data", "admin", "basissets"))
TOL_E = {"hf": 1e-5, "uhf": 1e-5}  # hartree
TOL_E_DFT = 5e-5
TOL_S2 = 2e-3
TOL_F_REL, TOL_F_ABS = 0.01, 1e-5
DEGENERATE = 2e-5        # hartree: strengths of such states are compared as a sum


def run(exe, work, name, extra="", mol=None, method=None, basis=None):
    c = CASES[name]
    path = os.path.join(work, name + ".qm")
    with open(path, "w") as f:
        f.write("charge 0\nmultiplicity %d\nmethod %s\nbasis %s\nruntype energy\nconv_energy 1e-11\nconv_grad 1e-8\n%sgeometry\n" % (
            2 if options(name)[1] else 1, method or c[2], basis or c[1], extra))
        for a in MOLECULES[mol or c[0]]:
            f.write("%s %.10f %.10f %.10f\n" % a)
        f.write("end\n")
    return subprocess.run([exe, path], capture_output=True, text=True, cwd=work, env=ENV)


def block(out, name):
    m = re.search(r"^begin %s\b.*\n((?:.*\n)*?)end %s$" % (name, name), out, re.M)
    if not m:
        raise SystemExit("no block %s" % name)
    return [l.split() for l in m.group(1).splitlines()]


def groups(states):
    """Strengths summed over states that coincide, no triplets."""
    out = []
    for spin, e, f in (s[:3] for s in states):
        if spin == "triplet":
            continue
        if out and abs(out[-1][0] - e) < DEGENERATE:
            out[-1][1] += f
        else:
            out.append([e, f])
    return out


def main():
    exe = os.path.abspath(sys.argv[1])
    table = "--table" in sys.argv
    want = re.compile(sys.argv[sys.argv.index("--filter") + 1] if "--filter" in sys.argv else ".")
    ref = json.load(open(os.path.join(HERE, "oracle.json")))
    bad = 0

    def check(ok, text):
        nonlocal bad
        bad += not ok
        print("%s  %s" % ("ok  " if ok else "FAIL", text))

    with tempfile.TemporaryDirectory() as work:
        for name in filter(want.search, CASES):
            n = CASES[name][3]
            full, doublet = options(name)
            p = run(exe, work, name, "excited_states %d\nexcited_spin both\n%s" % (n, "excited_method full\n" if full else ""))
            if p.returncode:
                check(False, "%s: %s" % (name, p.stderr[-300:]))
                continue
            got = [(r[1], float(r[2]), float(r[5])) for r in block(p.stdout, "excited_states")]
            exp = ref[name]["states"]
            if table:
                for g, e in zip(got, exp):
                    print("      %-8s %.6f %.6f  %+.1e   f %.6f %s" % (g[0], g[1], e[1], g[1] - e[1], g[2], e[2]))
            same = [g[0] for g in got] == [e[0] for e in exp]
            de = max(abs(g[1] - e[1]) for g, e in zip(got, exp)) if same else 9
            check(same and de <= TOL_E.get(CASES[name][2], TOL_E_DFT), "%s: energies within %.1e Eh" % (name, de))
            gg, ge = groups(got), groups(exp)
            df = [abs(a[1] - b[1]) - TOL_F_REL * b[1] for a, b in zip(gg, ge)]
            rel = max([abs(a[1] - b[1]) / b[1] for a, b in zip(gg, ge) if b[1] > 1e-3] or [0])
            check(len(gg) == len(ge) and max(df) <= TOL_F_ABS, "%s: oscillator strengths within %.2f %%" % (name, 100 * rel))
            # the weights of the leading pairs never exceed the whole state
            w = {}
            for r in block(p.stdout, "excited_transitions"):
                w[r[0]] = w.get(r[0], 0) + float(r[4])
            check(len(w) == len(got) and all(0.5 < x < (1.01 if full else 1.0001) for x in w.values()), "%s: weights of the pairs" % name)

        if want.search("fitted"):
            name = "formaldehyde_b3lyp"
            extra = "excited_states 5\nexcited_spin both\n"
            a, b = run(exe, work, name, extra), run(exe, work, name, extra + "density_fitting true\n")
            check(a.returncode == 0 and b.returncode == 0, "fitted integrals run " + b.stderr[-200:])
            if not a.returncode and not b.returncode:
                d = max(abs(float(x[2]) - float(y[2])) for x, y in zip(block(a.stdout, "excited_states"), block(b.stdout, "excited_states")))
                check(d < 2e-4, "density fitting: energies within %.1e Eh of the exact integrals" % d)
            extra += "excited_method full\n"
            a, b = run(exe, work, name, extra), run(exe, work, name, extra + "density_fitting true\n")
            d = max(abs(float(x[2]) - float(y[2])) for x, y in zip(block(a.stdout, "excited_states"), block(b.stdout, "excited_states")))
            check(d < 2e-4, "density fitting, full: energies within %.1e Eh of the exact integrals" % d)
        if want.search("refusals"):
            for extra, word in (("solvent water\n", "solvent"), ("virtuals ivo\n", "ivo"), ("excited_spin quartet\n", "singlet"), ("excited_method rpa\n", "tda or full")):
                p = run(exe, work, "water_hf", "excited_states 2\n" + extra)
                check(p.returncode != 0 and word in p.stderr, "refused: " + extra.strip())
            p = run(exe, work, "water_hf", "excited_states 2\n", method="uhf")
            check(p.returncode != 0 and "closed shell" in p.stderr, "refused: unrestricted")
            p = run(exe, work, "butadiene_hf", "excited_states 2\nexcited_spin both\nexcited_method full\n")
            check(p.returncode == 0 and "no triplet states: the lowest has an imaginary energy" in p.stdout and
                  [r[1] for r in block(p.stdout, "excited_states")] == ["singlet"] * 2, "unstable for triplets: said, singlets given")
            p = run(exe, work, "water_hf")
            check(p.returncode == 0 and "excited" not in p.stdout, "no block unless asked for")
    print("%d failed" % bad)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
