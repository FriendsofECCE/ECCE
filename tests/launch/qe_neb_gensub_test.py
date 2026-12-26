#!/usr/bin/env python3
"""Quantum ESPRESSO NEB: the job script runs the neb.x beside pw.x (#182).

Stand-ins for the programs write down who was called; the input is the stored
one of parsers_qe_neb and the whole script is run by sh.
"""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import qe_bands_gensub_test as b   # noqa: E402

DECK = os.path.join(b.REPO, "tests", "parsers", "expected", "qe-neb.txt")
PROGRAM = """#!/bin/sh
echo "${0##*/} $1" >> "$CALLS"
echo "     Program NEB v.6.7 starts"
exit ${FAKE:-0}
"""


def main():
    g = b.q.Gensub()
    try:
        bench = b.Bench(g)
        for name in ("pw.x", "neb.x"):
            b.write(os.path.join(bench.bin, name), PROGRAM, 0o755)
        deck = open(DECK).read()
        user = "QuantumESPRESSOCommand: %s -in $inFile > $outFile 2>&1\n" % os.path.join(bench.bin, "pw.x")
        for what, kw, want in (("serial", {}, ["neb.x -in"]),
                               ("mpirun", {"procs": 4}, ["mpirun 4", "neb.x -in"]),
                               ("a user's command with pw.x", {"config": user}, ["neb.x -in"])):
            status, calls, output, text, run = bench.run(deck, **kw)
            if not b.check(status == 0 and calls == want and "Program NEB" in output,
                           "%s: neb.x is run once (%s, %s)" % (what, status, calls)):
                print(text[-1500:])
        status, calls, output, text, run = bench.run(deck, "3")
        b.check(status == 3 and calls == ["neb.x -in"], "a failed neb.x fails the job (%s, %s)" % (status, calls))
        plain = deck[deck.index("&CONTROL"):].replace("BEGIN_POSITIONS\nFIRST_IMAGE\n", "")
        plain = plain[:plain.index("LAST_IMAGE")] + "K_POINTS gamma\n"
        status, calls, output, text, run = bench.run(plain)
        b.check(calls == ["pw.x -in"], "an input of pw.x still runs pw.x (%s)" % calls)
        os.remove(os.path.join(bench.bin, "neb.x"))
        status, calls, output, text, run = bench.run(deck)
        b.check(status not in (0, None) and not calls and "neb.x was not found beside pw.x" in text + output,
                "a missing neb.x is named (%s, %s)" % (status, calls))
    finally:
        g.close()
    print("FAILED: %s" % "; ".join(b.failures) if b.failures else "PASSED")
    return 1 if b.failures else 0


if __name__ == "__main__":
    sys.exit(main())
