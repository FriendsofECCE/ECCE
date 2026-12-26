#!/usr/bin/env python3
"""Each energy of a MOPAC Geometry Trace belongs to its structure.

MOPAC prints the input geometry and the final one; the energy of the first is
that of cycle 1, or the final one when nothing moved.
"""
from pathlib import Path
import re
import subprocess
import sys
import tempfile

from eccejobmonitor_sim import read_desc, replay

REPO = Path(__file__).resolve().parents[2]
SCRIPTS = REPO / "scripts/parsers"
FIX = REPO / "tests/parsers/fixtures/mopac"
failures = 0


def check(what, got, want):
    global failures
    ok = got == want
    print("%s %s%s" % ("ok  " if ok else "FAIL", what, "" if ok else ": %s, not %s" % (got, want)))
    failures += not ok


def trace(text, folder):
    """(number of structures, energies) of one output read in `folder`."""
    output = Path(folder) / "out"
    output.write_text(text)
    out = ""
    for block in replay(read_desc(str(SCRIPTS / "mopac.desc")), str(output)).blocks:
        script = block.entry.rules.get("script")
        if script in ("mopac.energy", "mopac.startheat", "mopac.geomtrace"):
            out += subprocess.run([sys.executable, str(SCRIPTS / script), ".", "Geometry"],
                                  input="".join(block.lines).encode(), cwd=folder,
                                  stdout=subprocess.PIPE, check=True).stdout.decode()
    return (out.count("key: GEOMTRACE\n"),
            re.findall(r"key: TEVEC\n.*?values:\n(\S+)", out, re.S))


def read(name):
    return (FIX / name).read_text(errors="replace")


with tempfile.TemporaryDirectory() as folder:
    opt = read("ch4_opt.out")
    want = (2, ["-14.37980", "-14.40441"])
    check("optimisation", trace(opt, folder), want)
    # A run killed after its cycles leaves its start energy behind.
    trace(opt[:opt.index("FINAL HEAT")].replace("-14.37980", "-99.00000"), folder)
    check("after a killed run", trace(opt, folder), want)
    check("nothing moved", trace(read("h2o_grad.out"), folder), (2, ["-57.78812"] * 2))
    check("optimisation and vibrations", trace(read("ch4_geovib.out"), folder),
          (3, ["-14.37980", "-14.40441"]))
    check("optimised first, then vibrations", trace(read("ch4_force_nothermo.out"), folder),
          (3, ["-5.373629", "-14.40408"]))
    check("vibrations alone", trace(read("ch4_force.out"), folder)[1], [])
    echo = opt.index("CARTESIAN COORDINATES")
with tempfile.TemporaryDirectory() as folder:
    check("no input geometry: the final one alone",
          trace(opt[:echo] + opt[echo + 9:], folder), (1, ["-14.40441"]))
sys.exit(1 if failures else 0)
