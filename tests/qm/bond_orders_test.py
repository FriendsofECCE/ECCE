#!/usr/bin/env python3
"""ecce-qm Mayer bond orders against those ORCA printed (tests/parsers/fixtures/orca).

    bond_orders_test.py ECCE_QM_EXE [--slow]

The input is the one echoed in the ORCA output.  Closed shell: H2O (and, with
--slow, benzene); open shell (UHF): OH and NH2.  The same pairs must be listed,
with orders that agree to ORCA's four decimals (one unit of the last).
"""
import os, re, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
FIXTURES = os.path.join(HERE, os.pardir, "parsers", "fixtures", "orca")
CASES = ["h2o_sym", "oh_uhf", "nh2_epr"]
SLOW = ["c6h6_sym"]


def orca(name):
    """Input (method, basis, charge, multiplicity, atoms) and {(i, j): order}."""
    with open(os.path.join(FIXTURES, name + ".out"), errors="replace") as f:
        text = f.read()
    deck = re.findall(r"^\|\s*\d+> ?(.*)$", text, re.M)
    words = next(l for l in deck if l.startswith("!"))[1:].split()
    start = next(i for i, l in enumerate(deck) if l.startswith("* xyz"))
    end = next(i for i in range(start + 1, len(deck)) if deck[i].strip() == "*")
    block = text.rsplit("Mayer bond orders larger than", 1)[1].split("\n\n", 1)[0]
    orders = {(int(a), int(b)): float(v) for a, b, v in
              re.findall(r"B\(\s*(\d+)-\w+\s*,\s*(\d+)-\w+\s*\)\s*:\s*([\d.]+)", block)}
    return words[0].lower(), words[1], deck[start].split()[2:4], deck[start + 1:end], orders


def ecceqm(exe, method, basis, state, atoms, work):
    inp, out = os.path.join(work, "q.qmin"), os.path.join(work, "q.out")
    with open(inp, "w") as f:
        f.write("title t\ncharge %s\nmultiplicity %s\nmethod %s\nbasis %s\ngeometry\n%s\nend\n"
                % (state[0], state[1], method, basis, "\n".join(atoms)))
    subprocess.run([exe, "-o", out, inp], check=True, stdout=subprocess.DEVNULL)
    with open(out) as f:
        block = re.search(r"^begin bond_orders mayer.*?\n(.*?)^end bond_orders", f.read(), re.M | re.S)[1]
    rows = [l.split() for l in block.splitlines()]
    return {(int(r[0]), int(r[1])): float(r[5]) for r in rows}


def main():
    exe = os.path.abspath(sys.argv[1])
    fails = 0
    for name in CASES + (SLOW if "--slow" in sys.argv else []):
        *setup, want = orca(name)
        with tempfile.TemporaryDirectory(prefix="ecce-qmbo-") as work:
            got = ecceqm(exe, *setup, work)
        ok = bool(want) and got.keys() == want.keys() and all(abs(got[k] - want[k]) < 1e-4 for k in want)
        fails += not ok
        print("%-4s %s %s/%s" % ("ok" if ok else "FAIL", name, setup[0], setup[1]))
        for k in sorted(set(got) | set(want)):
            print("       %d-%d  ecce-qm %s  ORCA %s" % (*k, got.get(k), want.get(k)))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
