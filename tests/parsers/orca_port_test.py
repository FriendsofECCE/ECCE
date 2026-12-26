#!/usr/bin/env python3
"""Perl-anchored ORCA energy/property records, including byte decoys."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

from eccejobmonitor_sim import read_desc, replay
from cases import CASES

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
SCRIPTS = Path(os.environ.get('ECCE_TEST_PARSERS_DIR') or REPO / "scripts/parsers")
NAMES = "dipoleorigin basispattern solv thermoconds s2 mulliken ezeropt quadpole pntgrp etime dipole solvmodel espcharge energydecomp deltae energy egradvec thermo".split()
GOLDEN = HERE / "expected/orca-port.json"

# Each marked field is mutated independently; separate rows exercise every
# alternative and the stop/norm patterns, including the four thermo keys.
SITES = [
    ("dipoleorigin", "choice", "Choice of electric origin ... {mass}\n"),
    ("dipoleorigin", "charge", "Choice of electric origin ... {charge}\n"),
    ("dipoleorigin", "origin", "Choice of electric origin ... {origin}\n"),
    ("dipoleorigin", "zero", "Choice of electric origin ... {zero}\n"),
    ("basispattern", "group", " Group {1} Type {H} : pattern {{{311/11}}}\n"),
    ("basispattern", "stop", "Atom {1}\n Group 1 Type H : pattern {{311}}\n"),
    ("solv", "value", "SMD CDS : {0.0023} Eh\n"),
    ("thermoconds", "temp", "Temperature ... {298.15} K\n"),
    ("thermoconds", "pressure", "Pressure ... {1.00} atm\n"),
    ("s2", "value", "Expectation value of <S**2> : {0.753262}\n"),
    ("mulliken", "atom", " {0} {O} : {-0.354958}\n"),
    ("mulliken", "stop", "{Sum of atomic charges}\n 1 H : 0.2\n"),
    ("ezeropt", "value", "Zero point energy ... {0.10060519} Eh\n"),
    ("quadpole", "tensor", " TOT {-4.5} {-3.2} {-3.8} {-0.0} {0.0} {-0.0}\n"),
    ("pntgrp", "group", "Point Group: {C2v}, Symmetry Number: {2}\n"),
    ("etime", "time", "TOTAL RUN TIME: {1} days {2} hours {3} minutes {4} seconds\n"),
    ("dipole", "vector", "Total Dipole Moment : {-0.000000000} {0.0} {0.672453840}\n"),
    ("solvmodel", "epsilon", " Epsilon ... {78.3550}\n Epsilon function type ... CPCM\n"),
    ("solvmodel", "refrac", " Refrac ... {1.42}\n Epsilon ... 30.0\n Epsilon function type ... CPCM\nSolvent: ... CUSTOM\n"),
    ("solvmodel", "kind", " Epsilon function type ... {CPCM}\n"),
    ("solvmodel", "solvent", " Epsilon function type ... CPCM\nSolvent: ... {WATER}\n"),
    ("solvmodel", "custom", " Epsilon function type ... CPCM\n Epsilon ... {30.0}\nSolvent: ... CUSTOM\n"),
    ("solvmodel", "smd", "{SMD-CDS solvent descriptors}\n"),
    ("espcharge", "atom", " {0} {O} : {-0.618788}\n"),
    ("deltae", "iteration", " {5} {-74.9630125621605288} {-1.99e-02}\n"),
    ("energy", "value", "FINAL SINGLE POINT ENERGY {-74.965901192189}\n"),
    ("egradvec", "atom", " {1} {O} : {-0.0} {0.0} {0.043308540}\n"),
    ("egradvec", "no-symbol", " {1} : {-0.0} {0.0} {0.043308540}\n"),
    ("egradvec", "norm", " 1 O : -0.0 0.0 0.04\nNorm of the Cartesian gradient ... {0.0559560123}\n"),
]
for label in ("Nuclear Repulsion", "One Electron Energy", "Two Electron Energy", "Potential Energy", "Kinetic Energy"):
    SITES.append(("energydecomp", label.replace(" ", "-"), label + " : {-84.05269854845179} Eh\n"))
for label in ("Total thermal energy", "Total Enthalpy", "Final entropy term", "Final Gibbs free energy", "Final Gibbs free enthalpy"):
    SITES.append(("thermo", label.replace(" ", "-"), label + " ... {-231.94028769} Eh\n"))

MUTATIONS = [("nbsp", b"\xc2\xa0"), ("digit", b"\xd9\xa3"),
             ("word", b"\xc3\x85"), ("overflow", b"*****"),
             ("prefix", b"3x"), ("empty", b""), ("stray", b"\xff")]


def cases():
    desc = read_desc(str(SCRIPTS / "orca.desc"))
    fixtures = ("h2o_optfreq.out", "oh_uhf.out", "h2o_smd.out", "h2o_sym.out",
                "h2o_opt_chelpg.out", "ch4_ccpvtz_basis.out",
                "h2_ccsd_scan_step1.out", "hcn_irc.out")
    counts = {n: 0 for n in NAMES}
    for fixture in fixtures:
        definition = next(c for c in CASES if c["fixture"] == "orca/" + fixture)
        argv = list(definition["parse_args"])
        result = replay(desc, str(HERE / "fixtures/orca" / fixture))
        assert result.runaway is None, fixture
        seen = {}
        for entry in desc.live_entries():
            if entry.script not in ["orca." + n for n in NAMES]:
                continue
            # The entry's place among those of its script: a line number moves with every new entry.
            rank = seen[entry.script] = seen.get(entry.script, -1) + 1
            for i, block in enumerate(result.delivered_for(entry)):
                name = "real/{}/{}/{}-{}".format(fixture, entry.script, rank, i)
                counts[entry.script[5:]] += 1
                yield name, entry.script, block.text.encode("utf-8"), argv
    assert all(counts.values()), counts
    # These tables have anchored atom rows: NBSP-led decoys must not add atoms.
    for script, clean in (("mulliken", b" 0 O : -0.35\n 1 H : 0.35\n"),
                          ("espcharge", b" 0 O : -0.35\n 1 H : 0.35\n"),
                          ("egradvec", b" 1 O : 0.0 0.0 0.04\n 2 H : 0.0 0.0 -0.04\n")):
        yield "decoy/" + script + "/clean", "orca." + script, clean, [".", "Energy"]
        data = b"\xff stray byte\n\xc2\xa0 999 H : 3.0 3.0 3.0\n" + clean
        yield "decoy/" + script + "/bytes", "orca." + script, data, [".", "Energy"]
    import re
    for script, site, template in SITES:
        # Double braces are literal pattern braces, single braces mark fields.
        protected = template.replace("{{{", "\x01{").replace("}}}", "}\x02").replace("{{", "\x01").replace("}}", "\x02")
        spans = list(re.finditer(r"\{([^{}]*)\}", protected, re.ASCII))
        def render(which=-1, value=b""):
            parts, pos = [], 0
            for j, match in enumerate(spans):
                parts.extend([protected[pos:match.start()].encode("utf-8"),
                              value if which == j else match.group(1).encode("utf-8")])
                pos = match.end()
            parts.append(protected[pos:].encode("utf-8"))
            return b"".join(parts).replace(b"\x01", b"{").replace(b"\x02", b"}")
        clean = render()
        stem = "site/{}/{}".format(script, site)
        yield stem + "/clean", "orca." + script, clean, [".", "IRC"]
        for label, value in MUTATIONS:
            for i in range(len(spans)):
                yield stem + "/{}-{}".format(i, label), "orca." + script, render(i, value), [".", "IRC"]
            rows = clean.splitlines(keepends=True)
            for row in range(len(rows)):
                altered = b"".join(rows[:row]) + value + b"".join(rows[row:])
                yield stem + "/leading-{}-{}".format(label, row), "orca." + script, altered, [".", "IRC"]
        yield stem + "/bare-cr", "orca." + script, clean.replace(b"\n", b"\r "), [".", "IRC"]
        yield stem + "/cut", "orca." + script, clean[:-1], [".", "IRC"]
    for script in NAMES:
        yield "empty/" + script, "orca." + script, b"", [".", "Energy"]
    for key, run in (("missing", "IRC"), (".", "Energy"), (".", "irc")):
        yield "energy-file/" + key + "/" + run, "orca.energy", b"FINAL SINGLE POINT ENERGY -74.0\n", [key, run]


def execute(script, data, args, directory, interpreter):
    with tempfile.TemporaryDirectory(prefix=".orca-port-", dir=str(REPO)) as work:
        # A structure was printed before the energy; the file is newer than the Perl.
        step = Path(work) / "orcaTraceStep"
        step.touch()
        cmd = ([interpreter] if interpreter else []) + [str(directory / script)] + args
        proc = subprocess.run(cmd,
                              input=data, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                              cwd=work, timeout=30)
        step.unlink(missing_ok=True)
        files = {str(p.relative_to(work)): p.read_bytes().hex()
                 for p in sorted(Path(work).rglob("*")) if p.is_file()}
        return dict(stdout=proc.stdout.hex(), stderr=proc.stderr.hex(), rc=proc.returncode, files=files)


def artifacts(root, name, record):
    dest = root / name
    dest.mkdir(parents=True, exist_ok=True)
    for channel in ("stdout", "stderr"):
        (dest / channel).write_bytes(bytes.fromhex(record[channel]))
    (dest / "rc").write_text(str(record["rc"]) + "\n", encoding="ascii")
    (dest / "files.json").write_text(json.dumps(record["files"], sort_keys=True) + "\n", encoding="ascii")
    for path, data in record["files"].items():
        p = dest / "written" / path
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_bytes(bytes.fromhex(data))


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--capture", type=Path, help="original Perl scripts from git")
    ap.add_argument("--golden-output", type=Path)
    ap.add_argument("--artifacts", type=Path)
    args = ap.parse_args()
    expected = {} if args.capture else json.loads(GOLDEN.read_text(encoding="utf-8"))
    captured, totals, decoys = {}, {}, {}
    dispatched = set()
    for name, script, data, argv in cases():
        got = execute(script, data, argv, SCRIPTS, sys.executable)
        if args.capture:
            want = execute(script, data, argv, args.capture.resolve(), "perl")
        else:
            want = expected[name]["record"]
        captured[name] = dict(input_sha256=hashlib.sha256(data).hexdigest(), script=script, argv=argv, record=want)
        if not args.capture:
            assert captured[name] == expected[name], name + ": input/golden drift"
        if args.artifacts:
            artifacts(args.artifacts / "perl", name, want)
            artifacts(args.artifacts / "python", name, got)
        # The spin populations came after the port: compare what Perl knew.
        if script == "orca.mulliken" and not args.capture:
            got["stdout"] = got["stdout"].partition(b"key: SPINMOM".hex())[0]
        assert got == want, "{}\nPerl: {}\nPython: {}".format(name, want, got)
        if os.name != "nt" and script not in dispatched:
            direct = execute(script, data, argv, SCRIPTS, None)
            assert direct == want, script + ": shebang dispatch differs"
            if args.artifacts:
                artifacts(args.artifacts / "perl", "shebang/" + script, want)
                artifacts(args.artifacts / "python", "shebang/" + script, direct)
            dispatched.add(script)
        if name.startswith("decoy/"):
            decoys[name] = got
        totals[script] = totals.get(script, 0) + 1
    for script in ("mulliken", "espcharge", "egradvec"):
        assert decoys["decoy/" + script + "/clean"] == decoys["decoy/" + script + "/bytes"]
    if args.golden_output:
        assert args.capture, "goldens must come from the original Perl"
        args.golden_output.write_text(json.dumps(captured, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    else:
        assert set(captured) == set(expected), "missing or extra golden cases"
    for script, count in sorted(totals.items()):
        print("PASS {}: {} comparisons (stdout, stderr, rc, every written file)".format(script, count))
    print("PASS {} direct shebang dispatches".format(len(dispatched)))
    print("PASS {} total cases; {} mutation templates; 3 clean/decoy pairs".format(sum(totals.values()), len(SITES)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
