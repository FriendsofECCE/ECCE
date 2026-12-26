#!/usr/bin/env python3
"""Each script of a .desc file has a first name of its own.

The client finds a section's script by the first name of its header alone, and
the last section in the file wins (JCode::parseEntry, src/dsm/xml/JCode.C).  Two
sections that share the first name but not the script therefore both run the
later script, and the results of the other are silently not stored.
Also runs the ORCA cases that lose results that way, with the client's choice.
"""
import os
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from eccejobmonitor_sim import read_desc, replay, run_parser  # noqa: E402

REPO = os.path.dirname(os.path.dirname(HERE))
PARSERS = os.path.join(REPO, "scripts", "parsers")
fails = 0


def check(ok, text):
    global fails
    fails += not ok
    print(("ok    " if ok else "FAIL  ") + text)


found = []
for base in ("scripts", "packs", "data"):
    for folder, dirs, files in os.walk(os.path.join(REPO, base)):
        found += [os.path.join(folder, f) for f in files if f.endswith(".desc")]
check(len(found) >= 15, "%d .desc files" % len(found))
for path in sorted(found):
    seen = {}
    with open(path, encoding="utf-8", errors="replace") as stream:
        name = None
        for line in stream:
            if line.startswith("["):
                name = None if line.startswith("[END]") else line[1:line.index("]")].lower()
            elif name and line.startswith("Script"):
                seen.setdefault(name, set()).add(line.partition("=")[2].strip())
    clash = {k: sorted(v) for k, v in seen.items() if len(v) > 1}
    check(not clash, "%s%s" % (os.path.relpath(path, REPO),
                               ": one first name, two scripts: %s" % clash if clash else ""))

desc = read_desc(os.path.join(PARSERS, "orca.desc"))
for fixture, runtype, want in (("h2o_opt.out", "Geometry", ("GEOMTRACE", "TEVEC")),
                               ("hcn_irc.out", "IRC", ("IRCCOORD", "IRCENERGY")),
                               ("hcn_nebci.out", "Transition State (NEB-CI)", ("IRCCOORD", "IRCENERGY")),
                               # The orbitals once ran to the end of an NEB-TS output.
                               ("nebts.out", "Transition State (NEB-TS) + Frequencies",
                                ("TE", "VIBFREQ", "EGIBBS"))):
    result = replay(desc, os.path.join(HERE, "fixtures", "orca", fixture))
    # In the order of the output, in one folder: orca.energy asks for a file
    # that orca.geomtrace leaves.
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as work:
        text = ""
        pairs = [(e, b) for e in desc.live_entries() for b in result.delivered_for(e)
                 if set(e.keys) & set(want) and e.keys[0] != "IRCPOINT"]
        for entry, block in sorted(pairs, key=lambda p: p[1].begin_line):
            text += run_parser(PARSERS, entry, block, (".", runtype, "DFT", "B3LYP", "0"), work)[0]
    for key in want:
        check("key: " + key + "\n" in text, "%s: %s stored" % (fixture, key))
sys.exit(1 if fails else 0)
