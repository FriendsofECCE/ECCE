#!/usr/bin/env python3
"""QE .desc replay and hostile fields against the original Perl byte contract.

python3 tests/parsers/qe_port_test.py
python3 tests/parsers/qe_port_test.py --original TREE --artifacts DIR --write-golden

Only an original Perl tree may capture the golden. Records include stdout,
stderr, return status and every side file after each ordered invocation.
"""
import argparse
import base64
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile

from eccejobmonitor_sim import read_desc, replay

REPO = Path(__file__).resolve().parents[2]
SCRIPTS = Path(os.environ.get("ECCE_TEST_PARSERS_DIR") or REPO / "scripts/parsers")
FIX = REPO / "tests/parsers/fixtures/qe"
GOLDEN = REPO / "tests/parsers/expected/qe-port.json"
NAMES = "deltae disp egradvec energy ewvec geomtrace hubbard latvec mdstep stress time version".split()
MUTATIONS = (("nbsp", b"\xc2\xa0"), ("digit", b"\xd9\xa3"), ("word", b"\xc3\x85"),
             ("overflow", b"*****"), ("prefix", b"3x"), ("empty", b""), ("stray", b"\xff"))
ARGS = (".", "GeomOpt", "PW", "PW", "0")


def inputs(work):
    desc = read_desc(str(SCRIPTS / "qe.desc"))
    fixtures = "si_scf h2o_gamma al_smear h2o_relax si_vcrelax si_md nio_u ar2_d3 co_xdm".split()
    for name in fixtures + ["si_scf_bytes"]:
        source = FIX / (("si_scf" if name == "si_scf_bytes" else name) + ".pwout")
        data = source.read_bytes()
        if name == "si_scf_bytes":
            # The decoy reaches the force parser but must never become an atom.
            marker = b"     Forces acting on atoms"
            start = data.index(b"\n", data.index(marker)) + 1
            start = data.index(b"\n", start) + 1
            data = data[:start] + b"\xc2\xa0 atom 999 type 1 force = 9.0 9.0 9.0 \xff\n" + data[start:]
        # Latin-1 bridges the simulator's text API without losing input bytes.
        bridge = work / "replay.txt"
        bridge.write_text(data.decode("latin1"), encoding="utf-8")
        result = replay(desc, str(bridge))
        # The others never were Perl scripts: qe_bands_test.py, qe_md_test.py and cases.py have them.
        blocks = sorted(((b.begin_line, e, b) for e in desc.live_entries()
                         for b in result.delivered_for(e)), key=lambda row: row[0])
        assert blocks, name
        args = (".", "Dynamics" if name == "si_md" else "GeomOpt", "PW", "PW", "0")
        yield "real/" + name, [(e.script, b.text.encode("latin1"), args, {}) for _, e, b in blocks
                               if e.script[3:] in NAMES]

    templates = (
        ("accuracy", "deltae", b" estimated scf accuracy < 0.06133256D-02 Ry\n", b"", b""),
        ("dispersion", "disp", b" DFT-D3 Dispersion = -0.00146444D+00 Ry\n", b"", b""),
        ("force", "egradvec", b" atom 1 type 1 force = 1.0000 -2.0000 0.0000\n", b"", b""),
        ("total", "energy", b"! total energy = -22.82211442D+00 Ry\n", b"", b""),
        ("wave", "ewvec", b" total energy = -22.82070382D+00 Ry\n", b"", b""),
        ("positions-unit", "geomtrace", b"ATOMIC_POSITIONS (bohr)\n", b"", b" H2 1.0000 -2.0000 0.0000\n"),
        ("positions", "geomtrace", b" H2 1.0000 -2.0000 0.0000 0 1 0\n", b"ATOMIC_POSITIONS (angstrom)\n", b""),
        ("hubbard", "hubbard", b" Hubbard energy = 0.001234D-02 Ry\n", b"", b""),
        ("cell-unit", "latvec", b"CELL_PARAMETERS (bohr)\n", b"", b" 1.0000 0.0000 0.0000\n 0.0000 1.0000 0.0000\n 0.0000 0.0000 1.0000\n"),
        ("cell", "latvec", b" 1.0000 -0.0000 0.0000\n", b"CELL_PARAMETERS (angstrom)\n", b" 0.0000 1.0000 0.0000\n 0.0000 0.0000 1.0000\n"),
        ("cell-stop", "latvec", b" \n", b"CELL_PARAMETERS (angstrom)\n", b" 1.0000 0.0000 0.0000\n 0.0000 1.0000 0.0000\n 0.0000 0.0000 1.0000\n"),
        ("md-kinetic", "mdstep", b" kinetic energy (Ekin) = 0.00570026D+00 Ry\n", b"", b" temperature = 600.00000000 K\n Ekin + Etot (const) = -22.63961585 Ry\n"),
        ("md-temperature", "mdstep", b" temperature = 600.00000000D+00 K\n", b" kinetic energy (Ekin) = 0.00570026 Ry\n", b" Ekin + Etot (const) = -22.63961585 Ry\n"),
        ("md-constant", "mdstep", b" Ekin + Etot (const) = -22.63961585D+00 Ry\n", b" kinetic energy (Ekin) = 0.00570026 Ry\n temperature = 600.00000000 K\n", b""),
        ("pressure", "stress", b" total stress (Ry/bohr**3) (kbar) P= -197.94\n", b"", b" 1.0000 0.0000 0.0000 197.94 -0.00 0.00\n" * 3),
        ("stress", "stress", b" 1.0000 -0.0000 0.0000 197.94 -0.00 0.00\n", b" total stress P= 197.94\n", b" 1.0000 0.0000 0.0000 197.94 0.00 0.00\n" * 2),
        ("time", "time", b" PWSCF : 2h 1m22.35s CPU 1m23.45s WALL\n", b"", b""),
        ("time-bare", "time", b" PWSCF : 123.45 CPU 234.56 WALL\n", b"", b""),
        ("version", "version", b" Program PWSCF v.6.7MaX starts\n", b"", b""),
        ("version-short", "version", b" Program PWSCF starts\n", b"", b""),
    )
    for site, suffix, row, before, after in templates:
        yield "site/" + site + "/clean", [("qe." + suffix, before + row + after, ARGS, {})]
        spans = list(re.finditer(rb"\S+|\s+", row, re.ASCII))
        for index, span in enumerate(spans):
            for label, value in MUTATIONS:
                yield "site/{}/{}/{}".format(site, index, label), [
                    ("qe." + suffix, before + row[:span.start()] + value + row[span.end():] + after, ARGS, {})]
            for j, digit in enumerate(re.finditer(rb"\d+", span[0], re.ASCII)):
                start, end = span.start() + digit.start(), span.start() + digit.end()
                yield "site/{}/{}/digit-run-{}".format(site, index, j), [
                    ("qe." + suffix, before + row[:start] + b"\xd9\xa3" + row[end:] + after, ARGS, {})]
        for label, value in MUTATIONS:
            yield "site/{}/led/{}".format(site, label), [("qe." + suffix, before + value + row + after, ARGS, {})]
    for suffix in NAMES:
        yield "empty/" + suffix, [("qe." + suffix, b"", ARGS, {})]
    # Both runtime branches, refused units, and partial records affect stashes.
    for suffix, header, rows in (("geomtrace", b"ATOMIC_POSITIONS", b" H 1.0000 2.0000 3.0000\n"),
                                 ("latvec", b"CELL_PARAMETERS", b" 1.0000 2.0000 3.0000\n" * 3)):
        for unit in (b"angstrom", b"bohr", b"alat", b"crystal", b"ANGSTROM", b"\xc3\x85", b""):
            for run in ("GeomOpt", "Dynamics", "DYNAMICS"):
                yield "units/{}/{}/{}".format(suffix, unit.hex(), run), [
                    ("qe." + suffix, header + b" (" + unit + b")\n" + rows, (".", run), {})]
    for value in (b"0", b"-0", b"1E-05", b"1e999", b"1e-999", b"-1e999", b"3x", b"*****"):
        yield "number/" + value.hex(), [("qe.energy", b"! total energy = " + value + b" Ry\n", ARGS, {})]
    seed = {"qeStash.GEOMTRACE": b"raw geom \xff\n", "qeStash.LATTICEVEC": b"raw cell \xc2\xa0\n"}
    for run in ("GeomOpt", "Dynamics"):
        for suffix, data in (("energy", b"! total energy = -2.0 Ry\n"),
                             ("version", b"Program PWSCF v.7.5\xff\n")):
            yield "stashes/{}/{}".format(run, suffix), [("qe." + suffix, data, (".", run), seed)]


def snapshot(work):
    return {str(p.relative_to(work)): base64.b64encode(p.read_bytes()).decode("ascii")
            for p in sorted(work.rglob("*")) if p.is_file()}


def run(tree, perl, root):
    found = {}
    for name, actions in inputs(root):
        with tempfile.TemporaryDirectory(dir=str(root)) as scratch:
            work = Path(scratch)
            for index, (script, data, args, seed) in enumerate(actions):
                for path, content in seed.items():
                    (work / path).write_bytes(content)
                path = (tree / "scripts/parsers" if perl else SCRIPTS) / script
                if perl:
                    assert path.read_bytes().startswith(b"#!/usr/bin/env perl"), path
                command = ["perl" if perl else "python3", str(path)] + list(args)
                proc = subprocess.run(command, input=data, cwd=str(work),
                                      stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=30)
                result = dict(stdout=base64.b64encode(proc.stdout).decode("ascii"),
                              stderr=base64.b64encode(proc.stderr).decode("ascii"),
                              rc=proc.returncode, files=snapshot(work))
                found[name + "/" + str(index)] = dict(script=script, result=result)
    return found


def artifacts(target, results):
    target.mkdir(parents=True, exist_ok=True)
    for suffix in NAMES:
        script = "qe." + suffix
        selected = [(name, row["result"]) for name, row in results.items() if row["script"] == script]
        for channel in ("stdout", "stderr", "rc", "files"):
            body = bytearray()
            for name, result in selected:
                value = result[channel]
                data = (base64.b64decode(value) if channel in ("stdout", "stderr")
                        else json.dumps(value, sort_keys=True).encode("ascii"))
                body.extend(("{} {}\n".format(name, len(data))).encode("ascii") + data)
            (target / (script + "." + channel)).write_bytes(body)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--original", type=Path)
    parser.add_argument("--artifacts", type=Path)
    parser.add_argument("--write-golden", action="store_true")
    args = parser.parse_args()
    if args.write_golden and not args.original:
        parser.error("--write-golden requires --original")
    with tempfile.TemporaryDirectory(prefix="ecce-qe-port-") as scratch:
        work = Path(scratch)
        actual = run(REPO, False, work)
        expected = run(args.original.resolve(), True, work) if args.original else json.loads(GOLDEN.read_text(encoding="utf-8"))
    if args.artifacts:
        artifacts(args.artifacts / "python", actual)
        artifacts(args.artifacts / "perl", expected)
    assert actual and actual.keys() == expected.keys(), "case inventory differs"
    for row in actual.values():
        # Scratch files newer than the Perl scripts. STEP only marks the step a
        # stress would belong to; what is stored (stdout) is still compared.
        for name in ("TIME", "STEP"):
            row["result"]["files"].pop("qeStash." + name, None)
        # So is the tensor per step; expected/qe-si-vcrelax.txt holds its numbers.
        if row["script"] == "qe.stress":
            out = base64.b64decode(row["result"]["stdout"])
            out = re.sub(rb"key: STRESSVEC\n.*?\nEND\n", b"", out, flags=re.S)
            row["result"]["stdout"] = base64.b64encode(out).decode("ascii")
    differences = [name for name in actual if actual[name] != expected[name]]
    for name in differences[:20]:
        print("FAIL", name, "\nPerl:", expected[name], "\nPython:", actual[name])
    if differences:
        print("FAIL: {} of {} invocations differ".format(len(differences), len(actual)))
        return 1
    for name, row in actual.items():
        if name.startswith("real/si_scf_bytes/"):
            assert row == actual[name.replace("si_scf_bytes", "si_scf")], name
    if args.write_golden:
        GOLDEN.write_text(json.dumps(expected, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    for suffix in NAMES:
        script = "qe." + suffix
        rows = [row for row in actual.values() if row["script"] == script]
        assert rows and any(row["result"]["stdout"] for row in rows), script
        print("PASS {}: {} invocations; stdout, stderr, rc and files identical".format(script, len(rows)))
    print("PASS: {} invocations; Perl-anchored golden; clean/decoy identical".format(len(actual)))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
