#!/usr/bin/env python3
"""The Total Energy of an ORCA TD-DFT run is the ground state.

ORCA's "FINAL SINGLE POINT ENERGY" of a CIS/TD-DFT run is E(SCF) + DE(CIS) of
IRoot, the energy of an excited state.  TE (and the last TEVEC point) must be
the ground-state energy; the Energy Calculator and Compare Energies read TE.
The blocks are replayed in file order in one directory, as the client runs
them, because orca.energy reads what earlier scripts leave there.

    tests/parsers/orca_tddft_te_test.py
"""
import os
import re
import shutil
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SCRIPTS = os.path.join(os.path.dirname(os.path.dirname(HERE)), "scripts", "parsers")
sys.path.insert(0, HERE)

from eccejobmonitor_sim import read_desc, replay, run_parser, parse_parser_output  # noqa: E402

failures = 0


def check(cond, what):
    global failures
    if not cond:
        failures += 1
        print("FAIL", what)


def parsed(fixture):
    desc = read_desc(os.path.join(SCRIPTS, "orca.desc"))
    result = replay(desc, os.path.join(HERE, "fixtures", "orca", fixture))
    blocks = sorted((b.begin_line, i, e, b) for i, e in enumerate(desc.live_entries())
                    for b in result.delivered_for(e))
    work = tempfile.mkdtemp(prefix="ecce-orcate-")
    found = {}
    try:
        for _line, _i, entry, block in blocks:
            out, _err, _rc = run_parser(SCRIPTS, entry, block,
                                        (".", "Energy", "DFT", "B3LYP", "0"), workdir=work)
            for rec in parse_parser_output(out):
                found.setdefault(rec["key"], []).append(rec["flat"])
    finally:
        shutil.rmtree(work, True)
    return found


def printed(fixture, pattern):
    text = open(os.path.join(HERE, "fixtures", "orca", fixture), errors="replace").read()
    return [float(v) for v in re.findall(pattern, text, re.M)]


def energies(found, key):
    return [float(rec["values"].split()[-1]) for rec in found.get(key, [])]


def main():
    fixture = "h2co_tddft.out"
    found = parsed(fixture)
    scf = printed(fixture, r"^Total Energy\s+:\s+(-?\d+\.\d+) Eh")[-1]
    final = printed(fixture, r"^FINAL SINGLE POINT ENERGY\s+(-?\d+\.\d+)")[-1]
    te = energies(found, "TE")
    check(te, "%s: no TE" % fixture)
    if te:
        check(abs(te[-1] - scf) < 1e-8,
              "%s: TE %.12f is not the SCF total energy %.12f (FINAL, S1: %.12f)"
              % (fixture, te[-1], scf, final))
    tevec = energies(found, "TEVEC")
    if tevec and te:
        check(abs(tevec[-1] - te[-1]) < 1e-12, "%s: last TEVEC %s != TE %s" % (fixture, tevec[-1], te[-1]))
    check(found.get("EXCIENERGY"), "%s: excited states lost" % fixture)

    # A run without excited states keeps the final energy as it is printed.
    fixture = "h2o_optfreq.out"
    found = parsed(fixture)
    final = printed(fixture, r"^FINAL SINGLE POINT ENERGY\s+(-?\d+\.\d+)")[-1]
    te = energies(found, "TE")
    check(te and te[-1] == final, "%s: TE %s != FINAL %s" % (fixture, te[-1:] , final))

    print("orca_tddft_te: %d failure(s)" % failures)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
