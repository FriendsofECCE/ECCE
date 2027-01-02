#!/usr/bin/env python3
"""The Mulliken Charges panel colours the genchem examples' atoms by their charges.

    tests/apps/charge_colours_test.py [--build build-cmake] [--png DIR]

Water (O -2q, H +q each): oxygen full red, each hydrogen half blue, as -q would be half red.
C2 (rounding left -2e-6 and +2e-6): both atoms white, not one red and one blue.  The neutral
helium atom: white.  Exit status 77 (skip) without Xvfb or binaries."""

import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path[:0] = [HERE, os.path.join(REPO, "tests", "launch")]

import periodic_window as pw  # noqa: E402
from builder_overlay_test import check  # noqa: E402

PANEL = "Mulliken Charges"
WHITE = "1.000,1.000,1.000"
CASES = (("water", "intermolecular-interactions/ecceqm-h2o_monomer/stored/h2o_monomer",
          ["1.000,0.000,0.000", "0.500,0.500,1.000", "0.500,0.500,1.000"]),
         ("c2", "molecular-orbitals-of-diatomics/ecceqm-C2/stored/C2", [WHITE, WHITE]),
         ("he", "atoms/ecceqm-He/stored/He", [WHITE]))


def main():
    with pw.window("chargecolours", __doc__) as w:
        for name, stored, want in CASES:
            calc = w.copy(stored, name)
            text, _ = w.run(calc, ["hold 1", "panel " + PANEL, "hold 1", "atomcolours " + name], name, scene=True)
            wrong = [l for l in text.splitlines() if l.startswith("ECCE_VIEWER_SCENE:")]
            check(not wrong, "%s: every line of the script ran: %s" % (name, "; ".join(wrong)))
            m = re.search(r"^ATOMCOLOURS %s (\S+) ?(.*)$" % name, text, re.M)
            kind, seen = (m[1], m[2].split()) if m else ("-", [])
            check(kind == "own" and seen == want, "%s: atom colours %s %s, want %s" % (name, kind, seen, want))
    return pw.result()


if __name__ == "__main__":
    sys.exit(main())
