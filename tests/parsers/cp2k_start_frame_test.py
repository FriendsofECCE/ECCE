#!/usr/bin/env python3
"""The Geometry Trace of a CP2K optimisation begins with the starting structure.

CP2K prints it as no trajectory frame.  The scripts run here in one folder, as
in a job: the first structure belongs to the first energy.
"""
from pathlib import Path
import re
import subprocess
import sys
import tempfile

from eccejobmonitor_sim import read_desc, replay

REPO = Path(__file__).resolve().parents[2]
SCRIPTS = REPO / "scripts/parsers"
failures = 0


def check(ok, what, detail=""):
    global failures
    print("%s %s%s" % ("ok  " if ok else "FAIL", what, "" if ok else ": %s" % (detail,)))
    failures += not ok


def trace(text, folder):
    out = b""
    output = Path(folder) / "out"
    output.write_text(text)
    for block in replay(read_desc(str(SCRIPTS / "cp2k.desc")), str(output)).blocks:
        script = block.entry.rules.get("script")
        if script in ("cp2k.version", "cp2k.startgeom", "cp2k.energy", "cp2k.geomtrace"):
            out += subprocess.run([sys.executable, str(SCRIPTS / script), ".", "Geometry"],
                                  input="".join(block.lines).encode(), cwd=folder,
                                  stdout=subprocess.PIPE, check=True).stdout
    out = out.decode()
    frames = [[float(x) for x in m.split()] for m in
              re.findall(r"key: GEOMTRACE\n.*?values:\n(.*?)units:", out, re.S)]
    return frames, [float(x) for x in re.findall(r"key: TEVEC\n.*?values:\n(\S+)", out, re.S)]


text = (REPO / "tests/parsers/fixtures/cp2k/nio_u_opt.cp2kout").read_text()
energies = [float(x) for x in re.findall(r"ENERGY\| Total.*\s(-\S+)\n", text)]
with tempfile.TemporaryDirectory() as folder:
    for run in ("first", "repeated"):
        frames, te = trace(text, folder)
        check(len(frames) == len(te) == len(energies) == 4, run + " reading: one structure per energy",
              (len(frames), len(te)))
        check(all(abs(a - b) < 1e-8 for a, b in zip(te, energies)), run + ": energies in order", te)
        check(frames[0] == [0, 0, 0, 2.135, 2.115, 2.085], run + ": the start is first", frames[0])
    # The older wordings of the energy line, up to CP2K 2023.1.
    for unit in ("(a.u.):", "[a.u.]:"):
        frames, te = trace(text.replace("energy [hartree]", "energy " + unit), folder)
        check(len(frames) == 4 and te[:1] == energies[:1], unit + ": the start and its energy", te)
    # Without the table of atoms nothing takes the start's place.
    frames, te = trace(text.replace("1    1 Ni   28", "x    1 Ni   28"), folder)
    check(len(frames) == len(te) == 3, "no table of atoms: the frames alone", (len(frames), len(te)))
    single = (REPO / "tests/parsers/fixtures/cp2k/si_scf.cp2kout").read_text()
    check(trace(single, folder) == ([], []), "an energy calculation has no trace")
sys.exit(1 if failures else 0)
