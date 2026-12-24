#!/usr/bin/env python3
"""Compare the NWChem part B readers with original Perl or its captured hashes.

--original TREE --artifacts DIR records the byte streams for cmp/sha256sum.
--write-golden requires the original Perl and never captures the port.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile

from eccejobmonitor_sim import read_desc, replay

REPO = Path(__file__).resolve().parents[2]
SCRIPTS = Path(os.environ.get("ECCE_TEST_PARSERS_DIR") or REPO / "scripts/parsers")
FIXTURES = REPO / "tests/parsers/fixtures/nwchem"
GOLDEN = REPO / "tests/parsers/expected/nwchem-b-port.json"
NAMES = "mo molab nmr orbeng orbocc orbsym scalar spindipole spinspin symlab symmetry te thermo version vib vibfreq vibir mdheader mdout mdprop".split()
ARGS = (".", "Geometry", "SCF", "RHF", "0")
MUTATIONS = (("nbsp", b"\xc2\xa0"), ("digit", b"\xd9\xa3"),
             ("word", b"\xc3\x85"), ("overflow", b"*****"),
             ("prefix", b"3x"), ("empty", b""), ("stray", b"\xff"))
MD_NAMES = (b"Temperature", b"Pressure", b"Energy total", b"Energy potential",
            b"Energy kinetic", b"Energy vdw", b"Energy electrostatic", b"Volume")
SEED = {"parseSym": b"A1\nA2\nB1\nB2\n",
        "parseMD": b"".join(name + b" : " + str(i).encode("ascii") + b"\n"
                             for i, name in enumerate(MD_NAMES))}


def real_inputs(work):
    traces = ("h2o_opt", "h2o_freq", "nh3x_dummy_opt", "oh_hfine", "cp_h2o",
              "h2o_sym_optfreq", "oh_udft", "h2o_ccsdt", "h2o_sym_freq",
              "oh_uhf", "h2o_mp2ccsd", "h2o_prop", "oh_uccsdt")
    for descname in ("nwchem.desc", "metadyn.desc", "nwchemmd.desc"):
        desc = read_desc(str(SCRIPTS / descname))
        names = ("md_dynamics.prp",) if descname == "nwchemmd.desc" else tuple(n + ".eprint" for n in traces)
        for name in names:
            bridge = work / "bridge"
            bridge.write_text((FIXTURES / name).read_bytes().decode("latin1"), encoding="utf-8")
            result = replay(desc, str(bridge))
            assert not result.runaway, (descname, name)
            seeds = {}
            blocks = sorted((b for b in result.blocks if b.delivered), key=lambda b: b.begin_line)
            for i, block in enumerate(blocks):
                script = block.entry.script
                if not script.startswith("nwchem.") or script[len("nwchem."):] not in NAMES:
                    continue
                data = block.text.encode("latin1")
                case = "real/{}/{}/{}/{}".format(descname, name, script, i)
                yield case, script, data, ARGS, dict(seeds)
                if script == "nwchem.molab":
                    # ORBSYM's descriptor is deliberately disabled with NOT
                    # SUPPORTED; still compare its reader on real irrep bytes.
                    yield case + "/orbsym-direct", "nwchem.orbsym", data, ARGS, dict(seeds)
                if script == "nwchem.symlab":
                    # The actual auxiliary contents are checked against Perl;
                    # this seed only carries that block to subsequent calls.
                    seeds["parseSym"] = b"".join(line[:-1].strip(b" \t\n\r\f\v") + b"\n"
                                                   for line in data.splitlines(keepends=True)[1:]
                                                   if b"end%group irrep names" not in line)
                if script == "nwchem.mdheader":
                    patterns = (rb"^Temperature\s*K", rb"^Pressure\s*Pa", b"^Energy total",
                                b"^Energy potential", b"^Energy kinetic", b"^Energy van der Waals",
                                b"^Energy electrostatic", b"^Volume")
                    indices = [-1] * 8
                    for index, line in enumerate(data.splitlines()[1:]):
                        for j, pattern in enumerate(patterns):
                            if re.search(pattern, line, re.ASCII):
                                indices[j] = index
                    seeds["parseMD"] = b"".join(n + b" : " + str(j).encode("ascii") + b"\n" for n, j in zip(MD_NAMES, indices))
        # File= entries are handed the whole auxiliary output, without the
        # Begin/Skip/End extraction used for the primary trace.
        for entry in desc.table.values():
            if 'file' not in entry.rules:
                continue
            if entry.script == "nwchem.thermo":
                for name in ("h2o_freq_thermo.nwout", "h2o_freq_thermo_stray.nwout", "h2o_cosmo.nwout", "oh_uccsdt.nwout"):
                    yield "real/{}/{}".format(descname, name), entry.script, (FIXTURES / name).read_bytes(), ARGS, {}
            if entry.script == "nwchem.mdout":
                yield "real/nwchemmd.desc/md_energy.mdout", entry.script, (FIXTURES / "md_energy.mdout").read_bytes(), ARGS, {}


def templates():
    yield "mo", b"vectors%2 2%double\n1.0 2*0.0 ***** 3x\nend\n", {}
    yield "molab", b"alpha orbital symmetries\n1 2 3 4\norbital symmetries\n", SEED
    yield "symlab", b"group irrep names\n A1 \nB2\nend%group irrep names\n", {}
    yield "symmetry", b" C2v \n", {}
    for kind in ("orbeng", "orbocc", "orbsym", "vibfreq", "vibir"):
        label = {"orbsym": b"symmetries%3%int", "vibfreq": b"frequencies%3%double"}.get(kind, b"values%3%double")
        end = {"orbeng": b"end", "orbocc": b"task", "orbsym": b"task", "vibfreq": b"freq", "vibir": b"end"}[kind]
        yield kind, label + b"\n1.0 2.0 3.0\n" + end + b"\n", {}
    yield "vib", b"modes%3 2%double\n1.0 3x *****\nproj\ntask\n", {}
    for label in (b"begin%gradient norm", b"orbital gradient norm", b"all tasks cpu time", b"all tasks wall time",
                  b"nuclear repulsion", b"iterative total energy difference", b"rms error", b"one-electron",
                  b"two-electron", b"correlation energy", b"coulomb energy", b"exchange energy", b"S^2"):
        yield "scalar", label + b"\n-3.0\n", {}
    yield "te", b"task_energy%begin\n-3.0\n", {}
    yield "version", b"begin%version\nVersion 7.2.3\n", {}
    for kind, prefix, tensor, eigen, end in (
            ("nmr", b"nmr%begin%", b"shielding tensor", b"shielding eigenvalues", b"nmr%begin%exit%2"),
            ("spindipole", b"task_property spin-dipole%begin%", b"spin-dipole tensor", b"spin-dipole eigenvalues", b"spin-dipole%end%exit")):
        data = prefix + b"atom name\n O \n" + prefix + tensor + b"\n1 2 3\n4 5 6\n7 8 9\n"
        if kind == "nmr":
            data += prefix + b"shielding isotropic\n1.0\n" + prefix + b"shielding anisotropy\n2.0\n"
        data += prefix + eigen + b"\n1 2 3\n" + end + b"\n" + end + b"\n"
        yield kind, data, {}
    prefix = b"task_property spinspin%begin%"
    pair = (prefix + b"index atom one\n1\n" + prefix + b"index atom two\n2\n"
            + prefix + b"spinspin tensor\n1 2 3\n4 5 6\n7 8 9\n"
            + prefix + b"spinspin isotropic\n2.0\n")
    yield "spinspin", pair + pair.replace(b"one\n1", b"one\n2").replace(b"two\n2", b"two\n1") + b"spinspin%end%exit\nspinspin%end%exit\n", {}
    yield "mdheader", (b"100 11/30/26 00:00:00 1 0\nTemperature K\nPressure Pa\nEnergy total\nEnergy potential\n"
                       b"Energy kinetic\nEnergy van der Waals\nEnergy electrostatic\nVolume\n"), {}
    yield "mdout", b"Energy total 1.0\nEnergy electrostatic 2.0\nEnergy potential 3.0\nEnergy van der Waals 4.0\n", {}
    yield "mdprop", b"frame\n" + b"1.0E+00 -2.0E-01 3.0E+00 4.0E+00\n" * 10, SEED
    yield "thermo", (b"NWChem Nuclear Hessian and Frequency Analysis\n Total SCF energy = -75.000000\n"
                     b" Temperature = 298.15K\nZero-Point correction to Energy = 16.145 kcal/mol ( 0.025729 au)\n"
                     b"Thermal correction to Energy = 17.922 kcal/mol ( 0.028561 au)\n"
                     b"Thermal correction to Enthalpy = 18.515 kcal/mol ( 0.029505 au)\n"
                     b"Total Entropy = 45.039 cal/mol-K\ndielectric constant -eps- = 78.400\n"
                     b"solvname_long: unknown\ngas phase energy = -75.000\nsol phase energy = -75.010\n"
                     b"CCSD(T) total energy / hartree = -76.2097\nCCSD[T] total energy / hartree = -76.2096\n"
                     b"CCSD total energy / hartree = -76.2000\nCCSD correlation energy / hartree = -0.2000\n"
                     b"MBPT(2) total energy / hartree = -76.1000\nMBPT(2) correlation energy / hartree = -0.1000\n"), {}


def mutations(data):
    # Preserve an intact exit sentinel after each mutation of a tensor block:
    # the original Perl loops forever if its sole exit marker is destroyed.
    for i, span in enumerate(re.finditer(rb"\S+|\s+", data, re.ASCII)):
        for label, value in MUTATIONS:
            yield "{}/{}".format(i, label), data[:span.start()] + value + data[span.end():]
        for j, digit in enumerate(re.finditer(rb"\d+", span[0], re.ASCII)):
            begin, end = span.start() + digit.start(), span.start() + digit.end()
            yield "{}/digit-run-{}".format(i, j), data[:begin] + b"\xd9\xa3" + data[end:]
    for i, line in enumerate(data.splitlines(keepends=True)):
        start = sum(len(row) for row in data.splitlines(keepends=True)[:i])
        for label, value in MUTATIONS:
            yield "led/{}/{}".format(i, label), data[:start] + value + data[start:]


def inputs(work):
    yield from real_inputs(work)
    for i, (kind, data, seeds) in enumerate(templates()):
        yield "site/{}/{}/clean".format(kind, i), "nwchem." + kind, data, ARGS, seeds
        for label, changed in mutations(data):
            yield "site/{}/{}/{}".format(kind, i, label), "nwchem." + kind, changed, ARGS, seeds
    for kind in NAMES:
        if kind not in ("nmr", "spinspin", "spindipole"):
            yield "empty/" + kind, "nwchem." + kind, b"", ARGS, SEED
    for i, (label, value) in enumerate(MUTATIONS):
        for name in ("parseSym", "parseMD"):
            for case, data in mutations(SEED[name]):
                if label not in case:
                    continue
                seeds = dict(SEED)
                seeds[name] = data
                kind = "molab" if name == "parseSym" else "mdprop"
                source = b"alpha orbital symmetries\n1 2 3\n" if kind == "molab" else b"frame\n" + b"1.0E+00 2.0E+00 3.0E+00 4.0E+00\n" * 10
                yield "aux/{}/{}/{}".format(name, i, case), "nwchem." + kind, source, ARGS, seeds
    for i, args in enumerate(((".", "Energy", "SCF", "RHF", "0"), (".", "GeoVib", "DFT", "B3LYP", "1"))):
        for kind, data, seeds in templates():
            yield "args/{}/{}/{}".format(i, kind, hashlib.sha256(data).hexdigest()[:8]), "nwchem." + kind, data, args, seeds
    for kind, label in (("mo", b"beta vectors%2 2%double\n1.0\nend\n"),
                        ("orbeng", b"beta energies%2%double\n1.0\ntask\n"),
                        ("orbocc", b"beta occupations%2%double\n1.0\ntask\n"),
                        ("molab", b"BETA orbital symmetries\n1 2\n")):
        yield "beta/" + kind, "nwchem." + kind, label, ARGS, SEED
    for value in (b"-0", b"1e999", b"-1e999", b"1e-999", b"1D+03", b"1E+", b"3x", b"*****"):
        yield "number/" + value.hex(), "nwchem.vib", b"modes%3 1%double\n" + value + b"\nproj\n", ARGS, {}
    for value in (b"0.5", b"1.9", b"4.1", b"1e999", b"-0", b"1e-999"):
        yield "molab-number/" + value.hex(), "nwchem.molab", b"alpha\n" + value + b"\n", ARGS, SEED


def digest(data):
    return hashlib.sha256(data).hexdigest()


def capture(tree, original, case, script, data, args, seeds, work, artifacts):
    with tempfile.TemporaryDirectory(dir=str(work)) as scratch:
        directory = Path(scratch)
        for name, value in seeds.items():
            (directory / name).write_bytes(value)
        path = tree / "scripts/parsers" / script
        cmd = (["perl", str(path)] if original else ["python3", str(path)]) + list(args)
        proc = subprocess.run(cmd, input=data, cwd=str(directory), stdout=subprocess.PIPE,
                              stderr=subprocess.PIPE, timeout=10)
        files = {p.name: p.read_bytes() for p in directory.iterdir()
                 # nwchem.scalar's iteration count came after the Perl (#706)
                 if p.is_file() and p.name != 'parseScf'}
        values = dict(stdout=proc.stdout, stderr=proc.stderr, rc=str(proc.returncode).encode("ascii"),
                      files=b"".join(n.encode("ascii") + b"\0" + str(len(v)).encode("ascii") + b"\0" + v
                                     for n, v in sorted(files.items())))
        if artifacts:
            for channel, value in values.items():
                with (artifacts / (script + "." + channel)).open("ab") as target:
                    target.write(case.encode("ascii") + b" " + str(len(value)).encode("ascii") + b"\n" + value)
        return {key: digest(value) for key, value in values.items()}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--original", type=Path)
    parser.add_argument("--artifacts", type=Path)
    parser.add_argument("--write-golden", action="store_true")
    parser.add_argument("--golden", type=Path, default=GOLDEN)
    parser.add_argument("--oracle-only", action="store_true")
    args = parser.parse_args()
    if args.write_golden and not args.original:
        parser.error("--write-golden requires --original")
    if args.oracle_only and not (args.original and args.write_golden):
        parser.error("--oracle-only requires --original --write-golden")
    expected = {} if args.original else json.loads(args.golden.read_text(encoding="utf-8"))
    actual, counts, real = {}, {}, set()
    targets = {}
    if args.artifacts:
        for name in ("perl", "python"):
            target = args.artifacts / name
            target.mkdir(parents=True, exist_ok=True)
            for script in NAMES:
                for channel in ("stdout", "stderr", "rc", "files"):
                    (target / ("nwchem." + script + "." + channel)).write_bytes(b"")
            targets[name] = target
    with tempfile.TemporaryDirectory(prefix="ecce-nwchem-b-") as scratch:
        work = Path(scratch)
        for case, script, data, argv, seeds in inputs(work):
            assert case not in actual, case
            if args.original:
                expected[case] = capture(args.original.resolve(), True, case, script, data, argv, seeds, work, targets.get("perl"))
            actual[case] = (expected[case] if args.oracle_only else
                            capture(REPO, False, case, script, data, argv, seeds, work, targets.get("python")))
            if actual[case] != expected.get(case):
                print("FAIL: {} {}\nPerl {}\nPython {}".format(script, case, expected.get(case), actual[case]), flush=True)
                return 1
            counts[script] = counts.get(script, 0) + 1
            if case.startswith("real/"):
                real.add(script)
    assert actual.keys() == expected.keys(), "case inventory differs"
    assert real == {"nwchem." + n for n in NAMES}, "missing real-output coverage: " + str(set(counts) - real)
    for case in actual:
        if case.endswith("/h2o_freq_thermo_stray.nwout"):
            assert actual[case] == actual[case.replace("_stray", "")], case
    if args.write_golden:
        args.golden.write_text(json.dumps(expected, sort_keys=True, indent=2) + "\n", encoding="utf-8")
    if args.oracle_only:
        print("CAPTURE: {} invocations from original Perl; golden written".format(len(expected)))
        return 0
    for script, count in sorted(counts.items()):
        print("PASS {}: {} invocations; stdout, stderr, rc, files identical".format(script, count))
    print("PASS: {} Perl-anchored invocations; every script exercised on real output".format(len(actual)))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
