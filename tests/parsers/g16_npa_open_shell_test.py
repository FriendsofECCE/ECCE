#!/usr/bin/env python3
"""NPA of an open-shell Gaussian run holds the atoms' natural charges.

    tests/parsers/g16_npa_open_shell_test.py

NBO prints an open-shell NPA summary three times: for the total density, then
under the "Alpha spin orbitals" and "Beta  spin orbitals" banners once per
spin (tests/npa/make_fixtures.py reads the same three tables).  The per-spin
tables have a Charge column too, but it is Z/2 minus that spin's population,
not the atom's charge.  The synthetic log below has two geometries (as an
optimisation prints) of a methyl radical, each with its three tables; NPA
must end as the second geometry's total-density charges, and a closed-shell
table must still be read.
"""
import os
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
SCRIPTS = os.path.join(REPO, "scripts", "parsers")
sys.path.insert(0, HERE)
from eccejobmonitor_sim import (read_desc, replay, run_parser,   # noqa: E402
                                parse_parser_output)

HEAD = """\
                                       Natural Population
                Natural  -----------------------------------------------
    Atom  No    Charge         Core      Valence    Rydberg      Total
 -----------------------------------------------------------------------
"""
RULE = " =======================================================================\n"


def table(rows):
    """One NBO summary; rows = (symbol, charge, total population)."""
    out = "\n Summary of Natural Population Analysis:\n\n" + HEAD
    for i, (sym, q, pop) in enumerate(rows, 1):
        core = 1.99920 if sym == "C" else 0.0
        out += "%7s %4d %10.5f %12.5f %11.5f %10.5f %11.5f\n" % (
            sym, i, q, core, pop - core - 0.00200, 0.00200, pop)
    tot = sum(r[2] for r in rows)
    out += RULE + "   * Total * %10.5f %12.5f %11.5f %10.5f %11.5f\n" % (
        sum(r[1] for r in rows), 1.99920, tot - 1.99920 - 0.002 * len(rows),
        0.002 * len(rows), tot)
    return out


def banner(spin):
    stars = "          " + "*" * 51 + "\n"
    return "\n" + stars + "          *******         %-5s spin orbitals         *******\n" % spin + stars


def open_shell(charges, spins):
    """Total, alpha and beta tables of one NBO run for CH3 (Z: 6, 1, 1, 1)."""
    z = [6, 1, 1, 1]
    syms = ["C", "H", "H", "H"]
    pop = [zz - q for zz, q in zip(z, charges)]
    alpha = [(p + s) / 2 for p, s in zip(pop, spins)]
    beta = [(p - s) / 2 for p, s in zip(pop, spins)]
    return (table(list(zip(syms, charges, pop)))
            + " Natural Electron Configuration\n\n"
            + banner("Alpha") + table([(s, zz / 2 - a, a) for s, zz, a in zip(syms, z, alpha)])
            + " NATURAL BOND ORBITAL ANALYSIS, alpha spin orbitals:\n"
            + banner("Beta") + table([(s, zz / 2 - b, b) for s, zz, b in zip(syms, z, beta)])
            + " NATURAL BOND ORBITAL ANALYSIS, beta spin orbitals:\n")


FIRST = [-0.48000, 0.16000, 0.16000, 0.16000]
FINAL = [-0.48669, 0.16224, 0.16222, 0.16223]
SPIN = [1.08514, -0.02838, -0.02838, -0.02838]
# [ROUTEFLAG] takes the route line and the three after it, so the route is
# followed by its rule and title as in a real log, not by a table.
ROUTE = " ----------------------------------------------------------------------\n \n Methyl radical\n \n"
LOG = (" #P UB3LYP/6-31G* Opt Pop=(NBO,full)\n" + ROUTE
       + open_shell(FIRST, SPIN) + "\n Optimization completed.\n"
       + open_shell(FINAL, SPIN) + "\n Normal termination of Gaussian 16\n")
CLOSED = (" #P RB3LYP/6-31G* Pop=NPA\n" + ROUTE
          + table([("O", -0.88855, 8.88855), ("H", 0.44427, 0.55573), ("H", 0.44428, 0.55572)])
          + "\n Normal termination of Gaussian 16\n")


def npa(text):
    """Every NPA record the log gives, in the order the monitor delivers them."""
    with tempfile.TemporaryDirectory() as work:
        path = os.path.join(work, "g16.log")
        with open(path, "w") as f:
            f.write(text)
        desc = read_desc(os.path.join(SCRIPTS, "gaussian-16.desc"))
        result = replay(desc, path)
        blocks = sorted(((b.begin_line, i, e, b) for i, e in enumerate(desc.live_entries())
                         for b in result.delivered_for(e)), key=lambda t: t[:2])
        out = []
        for _l, _i, entry, block in blocks:
            text, _err, _rc = run_parser(SCRIPTS, entry, block,
                                         (".", "GeoVib", "SCF", "UHF", "1"), workdir=work)
            out += [[float(v) for v in r["flat"]["values"].split()]
                    for r in parse_parser_output(text) if r["key"] == "NPA"]
        return out


def main():
    bad = []
    got = npa(LOG)
    if not got or got[-1] != FINAL:
        bad.append("open shell: NPA %s, want the total-density charges %s"
                   % (got[-1] if got else None, FINAL))
    for i, v in enumerate(got):
        if abs(sum(v)) > 1e-3:
            bad.append("open shell: NPA record %d sums to %.5f, not the charge 0"
                       % (i + 1, sum(v)))
    closed = npa(CLOSED)
    if not closed or closed[-1] != [-0.88855, 0.44427, 0.44428]:
        bad.append("closed shell: NPA %s" % closed)
    for b in bad:
        print("FAIL " + b)
    print("ok" if not bad else "%d failures" % len(bad))
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
