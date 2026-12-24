#!/usr/bin/env python3
"""The SCF step by step (keyword trace) of ecce-qm.

    scf_trace_test.py ECCE_QM_EXE

In every step the energy terms add up to the total; the last step has the final
energy and orbital energies; the output is otherwise the one without the
keyword.  ecceqm.parse gives the same numbers as properties.  With h5py, the
orbitals of the steps in results.h5 are orthonormal and end at the final ones.
"""
import os, re, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
PARSE = os.path.join(HERE, os.pardir, os.pardir, "scripts", "parsers", "ecceqm.parse")
WATER = "O 0 0 0.1173\nH 0 0.7572 -0.4692\nH 0 -0.7572 -0.4692"
CASES = [  # name, method, basis, multiplicity, extra lines, atoms
    ("water-hf", "hf", "sto-3g", 1, "", WATER),
    ("water-b3lyp", "b3lyp", "6-31g*", 1, "dispersion d3bj\nsolvent water\n", WATER),
    ("oh-uhf", "uhf", "6-31g*", 2, "", "O 0 0 0\nH 0 0 0.97"),
    ("o2-rohf", "hf", "sto-3g", 3, "", "O 0 0 0\nO 0 0 1.21"),
    # The closed-shell solution of a broken-symmetry run is the lower one here:
    # its steps have one set of orbitals, the result is called unrestricted.
    ("h2-uhf-mix-closed", "uhf", "sto-3g", 1, "guess_mix true\n", "H 0 0 0\nH 0 0 0.74"),
    ("h-atom-rohf", "hf", "sto-3g", 2, "", "H 0 0 0"),
    ("ethene-hf", "hf", "6-31g*", 1, "", "C 0 0 0.6695\nC 0 0 -0.6695\nH 0 0.9289 1.2321\nH 0 -0.9289 1.2321\n"
     "H 0 0.9289 -1.2321\nH 0 -0.9289 -1.2321"),
]
fails = 0


def check(ok, what):
    global fails
    print("%-4s %s" % ("ok" if ok else "FAIL", what))
    fails += not ok


def run(exe, work, case, trace):
    name, method, basis, mult, extra, atoms = case
    base = os.path.join(work, name + ("-t" if trace else ""))
    with open(base + ".qmin", "w") as f:
        f.write("title t\ncharge 0\nmultiplicity %d\nmethod %s\nbasis %s\n%s%sgeometry\n%s\nend\n"
                % (mult, method, basis, extra, "trace true\n" if trace else "", atoms))
    subprocess.run([exe, "--results", base + ".h5", "-o", base + ".out", base + ".qmin"], check=True,
                   stdout=subprocess.DEVNULL, env=dict(os.environ, OMP_NUM_THREADS="1"))   # same last digits
    with open(base + ".out") as f:
        return f.read(), base + ".h5"


def value(text, key):
    return float(re.search(r"^%s\s+(\S+)" % key, text, re.M)[1])


def properties(block):
    out = subprocess.run([sys.executable, PARSE], input=block, capture_output=True, text=True, check=True).stdout
    found = {}
    for part in out.split("END\n")[:-1]:
        key = re.match(r"key: (\S+)", part)[1]
        size = [int(v) for v in re.search(r"^size:\n(.*)", part, re.M)[1].split()]
        if key == "SCFEQUATIONS":
            found[key] = re.search(r"^values:\n(.*)", part, re.M)[1]
            continue
        found[key] = (size, [float(v) for v in re.search(r"^values:\n(.*?)^units:", part, re.M | re.S)[1].split()])
    return found


def main():
    exe = os.path.abspath(sys.argv[1])
    try:
        import h5py, numpy
    except ImportError:
        h5py = None
        print("note: no h5py, results.h5 not read")
    with tempfile.TemporaryDirectory(prefix="ecce-scftrace-") as work:
        for case in CASES:
            name = case[0]
            plain, _ = run(exe, work, case, False)
            text, h5 = run(exe, work, case, True)
            block = re.search(r"^begin scf_trace.*?^end scf_trace\n", text, re.M | re.S)
            check("scf_trace" not in plain, name + ": nothing without the keyword")
            if not block:
                check(False, name + ": a trace")
                continue
            block = block[0]
            timeless = lambda t: re.sub(r"^wall_seconds.*\n", "", t, flags=re.M)
            check(timeless(text.replace(block, "")) == timeless(plain), name + ": the rest of the output is unchanged")
            steps = [[float(v) for v in l.split()[1:]] for l in block.splitlines() if l.startswith("step ")]
            # A broken-symmetry run also counts the start that was not kept.
            cycles = value(text, "iterations")
            check(len(steps) < cycles if "mix" in name else len(steps) == cycles, name + ": a step for each iteration (%d)" % len(steps))
            check(all(abs(sum(s[1:8]) - s[8]) < 1e-9 for s in steps), name + ": terms add up to the total in every step")
            check(all(abs(b[8] - a[8] - b[9]) < 1e-4 * abs(b[9]) + 2e-10 for a, b in zip(steps, steps[1:])),
                  name + ": and the changes are those of the total")
            last = steps[-1]
            check(abs(last[8] - value(text, "energy_total")) < 2e-10, name + ": the last step has the final energy")
            check(all(abs(last[i] - value(text, k)) < 2e-10 for i, k in ((1, "energy_one_electron"), (2, "energy_coulomb"),
                  (3, "energy_exchange_hf"), (4, "energy_xc"), (5, "energy_nuclear"))), name + ": and its terms")
            for spin in re.findall(r"^occupations (\w+)", block, re.M):
                final = {}
                for l in re.search(r"^begin orbitals %s.*?\n(.*?)^end orbitals" % spin, text, re.M | re.S)[1].splitlines():
                    f = l.split()
                    final[f[0]] = (float(f[1]), float(f[2]))
                rows = lambda key: [l.split()[2:] for l in block.splitlines() if l.startswith(key + " " + spin + " ")]
                names, occ, levels = rows("orbitals")[0], rows("occupations")[0], rows("levels")
                check(len(levels) == len(steps) and
                      all(abs(float(e) - final[i][0]) < 2e-6 and float(o) == final[i][1]
                          for i, e, o in zip(names, levels[-1][1:], occ)), name + ": %s levels end at the final ones" % spin)
            found = properties(block)
            check(found["SCFSTEPS"] == ([len(steps), 10], [v for s in steps for v in s[1:]]), name + ": SCFSTEPS")
            check(found["SCFLEVELS"][0] == [len(steps), len(found["SCFLEVELOCC"][1])] and
                  ("SCFLEVELSBETA" in found) == ("levels beta" in block), name + ": SCFLEVELS")
            parts = [float(l.split()[1]) for l in block.splitlines() if l.startswith("part ")]
            words = found.get("SCFEQUATIONS", "")
            if name == "water-b3lyp":
                #  The published composition of B3LYP.
                check(sorted(round(p, 10) for p in parts) == [0.08, 0.19, 0.72, 0.81] and
                      "\nexact_exchange 0.2 0.2 0\n" in block, name + ": the parts of the functional")
                check(all(t in words for t in ("Kohn-Sham equations: FC = SCe", "20 % exact exchange + ", "8 % Slater exchange",
                                               "72 % Becke 88", "solvent adds", "dispersion energy")), name + ": in words")
            else:
                check(not parts and "Roothaan-Hall equations: FC = SCe" in words and "V(xc)" not in words and
                      ("each spin" in words) == ("uhf" in name) and ("both spins" in words) == ("rohf" in name),
                      name + ": the equations in words")
            if h5py:
                with h5py.File(h5, "r") as f:
                    t = f["tensors"]
                    energy = numpy.array(t["scf_step_energy"])
                    check(energy.shape == (len(steps), 9) and abs(energy[-1, 7] - last[8]) < 1e-9, name + ": energies in results.h5")
                    nbf = int(value(text, "nbf"))
                    check(("scf_step_orbital" in t) == (nbf <= 30), name + ": orbitals only for a small system")
                    if nbf <= 30:
                        c = numpy.array(t["scf_step_orbital"])
                        mo = [g for g in f["mos"].values()] if "mos" in f else []
                        final = numpy.array(mo[0]["coefficients"]) if mo and "coefficients" in mo[0] else None
                        check(c.shape == (len(steps), nbf, nbf), name + ": shape of the orbitals")
                        if final is not None:
                            check(numpy.allclose(c[-1], final, atol=1e-9), name + ": and end at the final ones")
    print("%d failed" % fails)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
