#!/usr/bin/env python3
"""Replay ORCA scan/IRC/NMR/EPR bytes against goldens captured from Perl."""
import argparse
import base64
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

from eccejobmonitor_sim import read_desc, replay

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
SCRIPTS = Path(os.environ.get('ECCE_TEST_PARSERS_DIR') or REPO / "scripts/parsers")
FIX = HERE / "fixtures/orca"
NAMES = "scangeom ircgeom scan irc geomtrace epr isoshield shieldtensor ircpoint irctrj".split()
NAMES = ["orca." + n for n in NAMES]
GOLDEN = HERE / "expected/orca-bytes.json"


def action(script, data, runtype="IRC"):
    return script, data, runtype


def scenarios():
    desc = read_desc(str(SCRIPTS / "orca.desc"))
    for fixture, runtype in (("h2_scan_mos.out", "Geometry"),
                             ("h2o2_dihedral_scan.out", "Geometry"),
                             ("hcn_irc4.out", "IRC"), ("h2o_opt.out", "Geometry"),
                             ("nh2_epr.out", "Energy"), ("h2o_nmr_chelpg.out", "Energy"),
                             ("nh2_epr_bytes.out", "Energy")):
        result = replay(desc, str(FIX / fixture))
        assert result.runaway is None, fixture
        blocks = sorted((b.begin_line, e, b) for e in desc.live_entries()
                        if e.script in NAMES or (runtype == "IRC" and e.script == "orca.energy")
                        for b in result.delivered_for(e))
        actions = [action(e.script, b.text.encode("utf-8").replace(b"\xef\xbf\xbd", b"\xff"), runtype)
                   for _, e, b in blocks]
        if fixture == "hcn_irc4.out":
            full = action("orca.ircgeom", (FIX / "hcn_irc4_IRC_Full_trj.xyz").read_bytes())
            yield "post-" + fixture, {}, actions + [full]
            # Follow reads drain before the buffered final summary; imports
            # have no Follow deliveries and keep the path's original order.
            summary = [a for a in actions if a[0] == "orca.irc"]
            actions = [a for a in actions if a[0] != "orca.irc"]
            for tag in ("F", "B"):
                data = (FIX / ("hcn_irc4_IRC_" + tag + "_trj.xyz")).read_bytes()
                name = "orca.orcain_IRC_" + tag + "_trj.xyz"
                cut = data.index(b"\n", data.index(b"\n") + 1) + 1
                actions += [action("orca.irctrj", ("#ECCE-FOLLOW %s 0\n" % name).encode() + data[:cut]),
                            action("orca.irctrj", ("#ECCE-FOLLOW %s %d\n" % (name, cut)).encode() + data[cut:]),
                            action("orca.irctrj", ("#ECCE-FOLLOW %s 0\n" % name).encode() + data)]
            actions += summary + [full]
        yield "real-" + fixture, {}, actions
    # File= entries bypass Begin/Skip/End and receive the complete file.
    for file, script, run in (("h2_scan_mos.allxyz", "orca.scangeom", "Geometry"),
                               ("h2o2_dihedral_scan.allxyz", "orca.scangeom", "Geometry"),
                               ("hcn_irc4_IRC_Full_trj.xyz", "orca.ircgeom", "IRC")):
        yield "file-" + file, {}, [action(script, (FIX / file).read_bytes(), run)]

    # Every pattern and coercion site has an independently named input.
    templates = [
        ("scangeom-row", "scangeom", b"1\nc\n{x} 1.0 2.0 3.0\n", b"H", "Geometry", {}),
        ("scangeom-value", "scangeom", b"1\nc\nH {x} 2.0 3.0\n", b"1.0", "Geometry", {}),
        ("scangeom-separator", "scangeom", b"1\nc\nH 1 2 3\n{x}\n1\nc\nH 4 5 6\n", b">", "Geometry", {}),
        ("ircgeom-count", "ircgeom", b"{x}\nc\nH 1 2 3\n", b"1", "IRC", {}),
        ("ircgeom-row", "ircgeom", b"1\nc\n{x} 1 2 3\n", b"H", "IRC", {}),
        ("ircgeom-value", "ircgeom", b"1\nc\nH {x} 2 3\n", b"1", "IRC", {}),
        ("scan-coordinate", "scan", b" {x} -2.000\n 2.000 -3.000\n 3.000 -4.000\n", b"1.234567", "Geometry", {}),
        ("scan-energy", "scan", b" 1.000 {x}\n 2.000 -3.000\n 3.000 -4.000\n", b"-2.000", "Geometry", {}),
        ("irc-summary", "irc", b" {x} -2.000 0.000 1.000 1.000 <= TS\n 1 -3.000 0.000 1.000 1.000\n", b"0", "IRC", {}),
        ("irc-energy", "irc", b" 0 -2.000 0.000 1.000 1.000 <= TS\n 1 {x} 0.000 1.000 1.000\n", b"-3.000", "IRC", {}),
        ("irc-ts", "irc", b" 0 -2.000 0.000 1.000 1.000 {x}\n 1 -3.000 0.000 1.000 1.000\n", b"<= TS", "IRC", {}),
        ("geomtrace-symbol", "geomtrace", b" {x} 1.0 2.0 3.0\n", b"H", "IRC", {}),
        ("geomtrace-value", "geomtrace", b" H {x} 2.0 3.0\n", b"1.0", "IRC", {}),
        ("isoshield-index", "isoshield", b" {x} H 1.0 2.0\n", b"0", "Energy", {}),
        ("isoshield-symbol", "isoshield", b" 0 {x} 1.0 2.0\n", b"H", "Energy", {}),
        ("isoshield-value", "isoshield", b" 0 H {x} 2.0\n", b"1.0", "Energy", {}),
        ("shield-nucleus", "shieldtensor", b" Nucleus {x}:\nTotal shielding tensor (ppm):\n1.0 2.0 3.0\n4.0 5.0 6.0\n7.0 8.0 9.0\n Total 1.0 2.0 3.0 iso=\n", b"0H", "Energy", {}),
        ("shield-header", "shieldtensor", b" Nucleus 0H:\n{x}\n1.0 2.0 3.0\n4.0 5.0 6.0\n7.0 8.0 9.0\n Total 1.0 2.0 3.0 iso=\n", b"Total shielding tensor (ppm):", "Energy", {}),
        ("shield-tensor", "shieldtensor", b" Nucleus 0H:\nTotal shielding tensor (ppm):\n{x} 2.0 3.0\n4.0 5.0 6.0\n7.0 8.0 9.0\n", b"1.0", "Energy", {}),
        ("shield-eigen", "shieldtensor", b" Nucleus 0H:\nTotal shielding tensor (ppm):\n1.0 2.0 3.0\n4.0 5.0 6.0\n7.0 8.0 9.0\n Total {x} 2.0 3.0 iso=\n", b"1.0", "Energy", {}),
        ("point-banner", "ircpoint", b" * {x} IRC *\n", b"FORWARD", "IRC", {"orcaIrcE": b"-1.0\n"}),
        ("point-index", "ircpoint", b" {x} -2.0 0.0 1.0 1.0\n", b"0", "IRC", {"orcaIrcDir": b"FORWARD\n", "orcaIrcPoints": b"0 -1.0\n"}),
        ("point-energy", "ircpoint", b" 0 {x} 0.0 1.0 1.0\n", b"-2.0", "IRC", {"orcaIrcDir": b"BACKWARD\n", "orcaIrcPoints": b"0 -1.0\n"}),
        ("trj-file", "irctrj", b"#ECCE-FOLLOW {x} 0\n1\nCoordinates E -1.0\nH 1 2 3\n", b"orca_IRC_B_trj.xyz", "IRC", {}),
        ("trj-offset", "irctrj", b"#ECCE-FOLLOW a {x}\n1\nCoordinates E -1.0\nH 1 2 3\n", b"0", "IRC", {}),
        ("trj-count", "irctrj", b"#ECCE-FOLLOW a 0\n{x}\nCoordinates E -1.0\nH 1 2 3\n", b"1", "IRC", {}),
        ("trj-comment", "irctrj", b"#ECCE-FOLLOW a 0\n1\n{x} E -1.0\nH 1 2 3\n", b"Coordinates", "IRC", {}),
        ("trj-energy", "irctrj", b"#ECCE-FOLLOW a 0\n1\nCoordinates E {x}\nH 1 2 3\n", b"-1.0", "IRC", {}),
        ("trj-xyz", "irctrj", b"#ECCE-FOLLOW a 0\n1\nCoordinates E -1.0\nH {x} 2 3\n", b"1", "IRC", {}),
    ]
    epr = (b" Nucleus 0H:\n A(Tot) 1 2 3 A(iso)=4\n"
           b" Quadrupole tensor eigenvalues (in MHz;\n e**2qQ = 1 MHz\n"
           b" e**2qQ/(4I*(2I-1)) = 2D-1 MHz\n eta = .3\n"
           b" EPR g-tensor done in 1\n Hyperfine and quadrupole coupling calculation done in 1\n")
    for site, token in (("nucleus", b"0H"), ("hyperfine", b"A(Tot) 1"),
                        ("quad-header", b"Quadrupole tensor eigenvalues (in MHz;"),
                        ("cq", b"= 1 MHz"), ("scale", b"2D-1"), ("eta", b".3"),
                        ("g-done", b"EPR g-tensor done in"),
                        ("a-done", b"Hyperfine and quadrupole coupling calculation done in")):
        templates.append(("epr-" + site, "epr", epr.replace(token, b"{x}", 1), token, "Energy", {}))
    templates.append(("epr-g", "epr", b" g(tot) {x} 2 3 iso=4\n EPR g-tensor done in\n", b"1", "Energy", {}))
    variants = [("clean", None), ("nbsp", b"\xc2\xa0"), ("digit", b"\xd9\xa3"),
                ("word", b"\xc3\x85"), ("overflow", b"*****"), ("prefix", b"3x"),
                ("empty", b""), ("stray", b"\xff")]
    for site, script, template, clean, run, initial in templates:
        for variant, value in variants:
            value = clean if value is None else value
            # NBSP leads the affected row, rather than replacing its field.
            if variant == "nbsp":
                data = template.replace(b"{x}", clean)
                pos = template.index(b"{x}")
                start = data.rfind(b"\n", 0, pos) + 1
                data = data[:start] + value + data[start:]
            else:
                data = template.replace(b"{x}", value)
            yield site + "-" + variant, initial, [action("orca." + script, data, run)]

    for token, val in variants:
        val = b"B" if val is None else val
        yield "scan-input-" + token, {"orca.orcain": b" Scan " + val + b"\n"}, [
            action("orca.scan", b" 1.0 -1.0\n 2.0 -2.0\n", "Geometry")]
        yield "irc-rank-" + token, {"orcaIrcFrames": b"TS\n", "orcaIrcPoints": val + b" -1.0\n0 -2.0\n"}, [
            action("orca.irc", b"0 -1.0 0.0 1.0 1.0 <= TS\n1 -2.0 0.0 1.0 1.0\n")]
        yield "point-state-" + token, {"orcaIrcDir": b"FORWARD\n", "orcaIrcPoints": val + b" -1.0\n"}, [
            action("orca.ircpoint", b" 0 -2.0 0.0 1.0 1.0\n")]
        yield "trj-state-" + token, {"orcaIrcTrj.a": val + b"\n", "orcaIrcXyz": b"H " + val + b" 2 3\n", "orcaIrcPoints": b"0 " + val + b"\n"}, [
            action("orca.irctrj", b"#ECCE-FOLLOW a 0\n1\nCoordinates E -1.0\nH 1 2 3\n")]
    for script in NAMES:
        yield script + "-wrong-runtype", {}, [action(script, b"\xff\n", "Energy")]
    yield "ircpoint-backward", {"orcaIrcDir": b"FORWARD\n", "orcaIrcPoints": b"0 -1.0\n1 -2.0\n"}, [
        action("orca.ircpoint", b" * BACKWARD IRC *\n"),
        action("orca.ircpoint", b" 0 -3.0 0.0 1.0 1.0\n")]
    yield "trj-gap-crlf", {}, [action("orca.irctrj", b"#ECCE-FOLLOW a 12\n1\r\nCoordinates E -1.0\r\nH 1 2 3\r\n")]
    yield "epr-partial", {}, [action("orca.epr", b" g(tot) 1 2 3 iso=4\n EPR g-tensor done in")]
    yield "scan-angle", {"orca.orcain": b" Scan A\n"}, [action("orca.scan", b"1.0 -1.0\n2.0 -2.0\n", "Geometry")]
    yield "scan-unit-heuristic", {}, [action("orca.scan", b"10.0 -1.0\n20.0 -2.0\n", "Geometry")]
    yield "ircpoint-no-energy", {}, [action("orca.ircpoint", b" * FORWARD IRC *\n")]
    yield "ircpoint-no-direction", {}, [action("orca.ircpoint", b" 0 -2.0 0.0 1.0 1.0\n")]
    yield "ircpoint-frames", {"orcaIrcFrames": b"TS\n", "orcaIrcPoints": b"0 -1.0\n1 -2.0\n", "orcaIrcDir": b"FORWARD\n"}, [action("orca.ircpoint", b" * BACKWARD IRC *\n")]
    yield "irc-rank-duplicate", {"orcaIrcFrames": b"TS\n", "orcaIrcPoints": b"1 -2.0\n1 -2.0\n0 -1.0\n"}, [action("orca.irc", b"0 -1.0 0.0 1.0 1.0 <= TS\n1 -2.0 0.0 1.0 1.0\n2 -3.0 0.0 1.0 1.0\n")]
    yield "trj-blank-points", {"orcaIrcPoints": b"\n \t\n0 -1.0\n"}, [action("orca.irctrj", b"#ECCE-FOLLOW a 0\n1\nCoordinates E -1.0\nH 1 2 3\n")]


def run(scripts, interpreter, artifacts):
    result = {}
    counts = dict.fromkeys(NAMES, 0)
    for label, initial, actions in scenarios():
        rows = []
        with tempfile.TemporaryDirectory(prefix="ecce-orca-bytes-") as work:
            for name, content in initial.items():
                Path(work, name).write_bytes(content)
            for index, (script, data, run_type) in enumerate(actions):
                path = scripts / script
                if not path.exists():
                    path = SCRIPTS / script
                language = interpreter if script in NAMES else None
                if language is None:
                    language = sys.executable
                # A structure was printed before each energy; newer than the Perl.
                step = Path(work, "orcaTraceStep")
                step.touch()
                proc = subprocess.run([language, str(path), ".", run_type, "SCF", "HF", "0"],
                                      input=data, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                      cwd=work, timeout=30)
                step.unlink(missing_ok=True)
                snapshot = {"stdout": proc.stdout, "stderr": proc.stderr,
                            "rc": str(proc.returncode).encode("ascii") + b"\n"}
                snapshot.update({"files/" + p.name: p.read_bytes() for p in Path(work).iterdir() if p.is_file()})
                rows.append({k: base64.b64encode(v).decode("ascii") for k, v in sorted(snapshot.items())})
                if script in counts:
                    counts[script] += 1
                if artifacts:
                    dest = artifacts / label / str(index)
                    for name, content in snapshot.items():
                        (dest / name).parent.mkdir(parents=True, exist_ok=True)
                        (dest / name).write_bytes(content)
        result[label] = rows
    assert all(counts.values()), counts
    assert result["real-nh2_epr.out"] == result["real-nh2_epr_bytes.out"], "decoys changed clean EPR values"
    for name, count in sorted(counts.items()):
        print("PASS {}: {} invocations (stdout, stderr, rc, all files)".format(name, count))
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--scripts", type=Path, default=SCRIPTS)
    parser.add_argument("--interpreter")
    parser.add_argument("--capture", type=Path)
    parser.add_argument("--artifacts", type=Path)
    args = parser.parse_args()
    actual = run(args.scripts, args.interpreter, args.artifacts)
    encoded = json.dumps(actual, sort_keys=True, indent=2) + "\n"
    if args.capture:
        args.capture.write_text(encoded, encoding="utf-8")
    else:
        expected = json.loads(GOLDEN.read_text(encoding="utf-8"))
        assert actual.keys() == expected.keys(), "scenario coverage changed"
        for label in actual:
            assert actual[label] == expected[label], "Perl mismatch: " + label
        print("PASS {} Perl-anchored scenarios".format(len(actual)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
