#!/usr/bin/env python3
"""Psi4 frequencies through the real Launch (#1613): an RHF/def2-SVP GeoVib
of water, the example of the pack's help.

Local data, no data server.  The deck is written by the pack's ai.psi4 (as
the Calculation Editor does), stored with a new calculation and run on
`localhost` through Launch, gensub, eccejobmaster, eccejobstore and
eccejobmonitor.  It must reach "completed" with what the Viewer reads:

  * VIBFREQ and VIBIR: 9 rows, the 6 translations and rotations at 0, then
    the 3 frequencies and IR intensities the output prints;
  * VIB (the Vibrational Frequencies panel): a displacement vector for each
    atom of each of the 9 modes, the 3 vibrations not zero;
  * EZEROPT, ETHERM, ENTHALPY, EGIBBS, ENTROPY (T*S) in hartree and
    THERMOTEMP (the Thermochemistry panel) as the output prints them;
  * TE, the output's final energy, and the help's frequencies (bend near
    1750 cm-1, stretches near 4150 and 4245 cm-1).

    tests/launch/psi4_freq_test.py [--build build-cmake] [--keep] [--psi4 PATH]

Exit status 77 (CTest SKIP) without Psi4 or the built binaries.
"""

import argparse
import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import harness  # noqa: E402
import psi4_test as p4  # noqa: E402
from harness import say  # noqa: E402

check = p4.check
HELP_FREQS = (1750.0, 4150.0, 4245.0)
THERMO = ("EZEROPT", "ETHERM", "ENTHALPY", "ENTROPY", "EGIBBS", "THERMOTEMP")


def stored(calc, key):
    """The numbers of a property file, after the XML declaration and the root's start tag."""
    with open(os.path.join(calc, "Props", key), errors="replace") as handle:
        body = handle.read().split(">", 2)[-1]
    return [float(v) for v in re.findall(r"[-+]?\d+\.\d+(?:[eE][-+]?\d+)?", body)]


def printed(text):
    """Frequencies, IR intensities and thermochemistry of the output's last frequency()."""
    block = text[text.rindex("==> Harmonic Vibrational Analysis <=="):]
    vib = block[:block.find("==> Thermochemistry Components <==")]
    freqs = [float("-" + w[:-1] if w.endswith("i") else w)
             for line in re.findall(r"^  Freq \[cm\^-1\](.*)$", vib, re.M) for w in line.split()]
    ir = [float(w) for line in re.findall(r"^  IR activ \[km/mol\](.*)$", vib, re.M) for w in line.split()]

    def eh(pattern):
        m = re.search(pattern + r".*?(-?\d+\.\d+) \[Eh\]", block, re.M)
        return float(m.group(1)) if m else None
    thermo = {"EZEROPT": eh(r"^\s+Correction ZPVE to E_e"),
              "ETHERM": eh(r"^\s+Total E, Thermal"),
              "ENTHALPY": eh(r"^\s+Total H, Enthalpy"),
              "EGIBBS": eh(r"^\s+Total G, Gibbs")}
    kelvin = re.search(r"^\s+Total G, Gibbs energy at\s+(\d+\.\d+) \[K\]", block, re.M)
    s = re.search(r"^\s+Total S .*?(-?\d+\.\d+) \[mEh/K\]", block, re.M)
    if kelvin and s:
        thermo["THERMOTEMP"] = float(kelvin.group(1))
        thermo["ENTROPY"] = float(kelvin.group(1)) * float(s.group(1)) / 1000
    return freqs, ir, thermo


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", help="the build tree (default: $ECCE_TEST_BUILD, else build-cmake)")
    ap.add_argument("--keep", action="store_true")
    ap.add_argument("--psi4", help="the Psi4 program")
    args = ap.parse_args()
    build = harness.buildtree.find(args.build)

    psi4 = p4.findPsi4(args.psi4)
    if not psi4:
        harness.skip("Psi4 is not installed (ECCE_PSI4, psi4 on PATH, ~/opt/psi4-env/bin/psi4)")
    harness.prerequisites(build, ())

    s = harness.Session(build, "psi4freq", {"Psi4": psi4}, local=True, keep=args.keep)
    os.environ["ECCE_PACK_DIRS"] = p4.packDirs(s.state)
    os.environ["ECCE_PACK_NO_NETWORK"] = "1"
    work = os.path.join(s.state, "decks")
    rundir = os.path.join(s.state, "run")
    shutil.rmtree(work, ignore_errors=True)
    shutil.rmtree(rundir, ignore_errors=True)
    os.makedirs(work)
    os.makedirs(rundir)
    try:
        if not s.services(True):
            check(False, "services came up")
            return 1
        say("== water, RHF/def2-SVP GeoVib")
        deck, xyz = p4.makeDeck(work, "water-geovib", "RHF", "GeoVib", p4.WATER, basis="library def2-svp\n")
        with open(deck) as f:
            check("frequency('scf'" in f.read(), "the input asks for frequency()")
        done = p4.run(s, "water-geovib", deck, xyz, rundir)
        if done:
            calc, url = done
            props = set(s.props(url))
            want = {"TE", "GEOMTRACE", "VIBFREQ", "VIBIR", "VIB"} | set(THERMO)
            check(want <= props, "stored: %s (missing %s)" % (sorted(want), sorted(want - props)))
            text = open(os.path.join(calc, "Outputs", "psi4.psi4out"), errors="replace").read()
            freqs, ir, thermo = printed(text)
            check(len(freqs) == 3 and len(ir) == 3,
                  "the output prints 3 frequencies and IR intensities (%s / %s)" % (freqs, ir))
            final = re.findall(r"^ECCE total energy = (-?\d+\.\d+)", text, re.M)
            if "TE" in props and final:
                te = stored(calc, "TE")
                check(te and abs(te[-1] - float(final[-1])) < 1e-6,
                      "TE %s is the output's final energy %s" % (te[-1:], final[-1]))
            if "VIBFREQ" in props:
                got = stored(calc, "VIBFREQ")
                check(len(got) == 9 and got[:6] == [0.0] * 6 and len(freqs) == 3
                      and all(abs(a - b) < 0.01 for a, b in zip(got[6:], freqs)),
                      "VIBFREQ %s: 6 zeros, then the printed %s" % (got, freqs))
                check(len(got) == 9 and all(abs(a - b) < 15 for a, b in zip(got[6:], HELP_FREQS)),
                      "the frequencies are near the help's %s" % (HELP_FREQS,))
            if "VIBIR" in props:
                got = stored(calc, "VIBIR")
                check(len(got) == 9 and got[:6] == [0.0] * 6 and len(ir) == 3
                      and all(abs(a - b) < 0.01 for a, b in zip(got[6:], ir)),
                      "VIBIR %s: 6 zeros, then the printed %s km/mol" % (got, ir))
            if "VIB" in props:
                modes = stored(calc, "VIB")
                check(len(modes) == 81 and not any(modes[:54])
                      and all(any(modes[54 + 9 * m:63 + 9 * m]) for m in range(3)),
                      "VIB: 9 modes x 3 atoms x 3, the 3 vibrations not zero (%d numbers)" % len(modes))
            for key in THERMO:
                if key in props and check(thermo.get(key) is not None, "the output prints %s" % key):
                    got = stored(calc, key)
                    check(got and abs(got[-1] - thermo[key]) < 1e-6,
                          "%s %s is the printed %s" % (key, got[-1:], thermo[key]))
    finally:
        left = s.stop()
        if left:
            say("  processes left: %s" % left)
    if p4.failures:
        say("FAILED: %d check(s): %s" % (len(p4.failures), "; ".join(p4.failures)))
        return 1
    say("PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
