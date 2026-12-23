#!/usr/bin/env python3
"""Runs ORCA on cases.py and writes orca/<case>.inp and oracle.json.

    gen_oracle.py ORCA_EXE WORK_DIR [CASE ...]
"""
import json, os, re, subprocess, sys
from cases import CASES, MOLECULES

HERE = os.path.dirname(os.path.abspath(__file__))
# No resolution of the identity, all electrons excited (ORCA freezes the core
# by default), ORCA's finest grid.
DECK = """! %s %s NORI NoFrozenCore VeryTightSCF DEFGRID3
%%maxcore 1500
%s
  nroots %d
  triplets true
  etol 1e-8
  rtol 1e-7
end
* xyz 0 1
%s*
"""


def parse(out):
    """[spin, hartree, strength (null for a triplet)] in the order ORCA prints."""
    states, spin = [], None
    for line in out.splitlines():
        m = re.search(r"EXCITED STATES \((SINGLETS|TRIPLETS)\)", line)
        if m:
            spin = m.group(1)[:-1].lower()
        m = re.match(r"STATE\s+\d+:\s+E=\s+(-?[\d.]+) au", line)
        if m:
            states.append([spin, float(m.group(1)), None])
    block = out.split("ABSORPTION SPECTRUM VIA TRANSITION ELECTRIC DIPOLE MOMENTS", 1)[1]
    rows = []
    for line in block.splitlines()[1:]:
        if "SPECTRUM" in line:
            break
        m = re.search(r"->\s+(\d+)-(\d)A\w*\s+([\d.]+)\s+[\d.]+\s+[\d.]+\s+([\d.]+)", line)
        if m and m.group(2) == "1":
            rows.append((float(m.group(3)) / 27.211386, float(m.group(4))))
    singlets = [s for s in states if s[0] == "singlet"]
    if len(rows) != len(singlets):
        raise SystemExit("spectrum rows: %d, singlets: %d" % (len(rows), len(singlets)))
    for s, (e, f) in zip(singlets, rows):
        if abs(e - s[1]) > 2e-5:
            raise SystemExit("spectrum rows are not in the order of the states")
        s[2] = f
    return states


def main():
    orca, work = sys.argv[1], sys.argv[2]
    path = os.path.join(HERE, "oracle.json")
    ref = json.load(open(path)) if os.path.exists(path) else {}
    os.makedirs(os.path.join(HERE, "orca"), exist_ok=True)
    for name in sys.argv[3:] or CASES:
        mol, basis, method, n, key = CASES[name]
        xyz = "".join("%s %.10f %.10f %.10f\n" % a for a in MOLECULES[mol])
        block = "%cis" if method == "hf" else "%tddft\n  tda true"
        deck = os.path.join(HERE, "orca", name + ".inp")
        with open(deck, "w") as f:
            f.write(DECK % (key, basis, block, n, xyz))
        d = os.path.join(work, name)
        os.makedirs(d, exist_ok=True)
        with open(deck) as f, open(os.path.join(d, name + ".inp"), "w") as g:
            g.write(f.read())
        out = subprocess.run([orca, name + ".inp"], cwd=d, capture_output=True, text=True).stdout
        with open(os.path.join(d, name + ".out"), "w") as f:
            f.write(out)
        e = float(re.findall(r"^Total Energy\s+:\s+(-?[\d.]+)", out, re.M)[0])
        ref[name] = {"scf_energy": e, "states": parse(out)}
        print(name, e, len(ref[name]["states"]), flush=True)
    with open(path, "w") as f:
        json.dump(ref, f, indent=1, sort_keys=True)
        f.write("\n")


if __name__ == "__main__":
    main()
