#!/usr/bin/env python3
"""Basis-set export through the package's own python.exe (#1334).

TGBSConfig::dump() runs each code's std2<Code> exporter as
"<ECCE_HOME>/python/python.exe" "<exporter>" with the basis dump on stdin
(Ecce::scriptCommand, Spawn::run).  This runs the same command over the
fixtures of tests/basis and compares the output, line endings aside, with
the golden files the Linux suite checks, once from the package as it is
and once through a path with a space in it.

    basis_export_win.py <unpacked ecce> <work dir>
"""

import glob
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
BASIS = os.path.join(os.path.dirname(HERE), "basis")
sys.path.insert(0, BASIS)
import run_tests  # noqa: E402  (the cases and their golden files)


def exporter(home, name):
    packs = glob.glob(os.path.join(home, "data", "client", "packs", "*", "parsers", name))
    return packs[0] if packs else os.path.join(home, "scripts", "parsers", name)


def run_all(home, work, tag):
    fwd = home.replace("\\", "/")
    env = {k: v for k, v in os.environ.items() if not k.upper().startswith("PYTHON")}
    env["ECCE_HOME"] = fwd
    failures = []
    for case in run_tests.CASES:
        argv = [fwd + "/python/python.exe", exporter(home, case["exporter"]).replace("\\", "/")]
        out = os.path.join(work, "%s-%s.out" % (tag, case["name"]))
        with open(os.path.join(BASIS, "fixtures", case["fixture"]), "rb") as i, \
                open(out, "wb") as o:
            p = subprocess.run(argv, stdin=i, stdout=o, stderr=subprocess.PIPE, env=env)
        got = open(out, "rb").read().replace(b"\r\n", b"\n")
        golden = os.path.join(BASIS, "expected", case["name"] + ".txt")
        want = open(golden, "rb").read().replace(b"\r\n", b"\n") if os.path.exists(golden) else None
        if p.returncode != 0:
            failures.append("%s %s: exit %d: %s" % (tag, case["name"], p.returncode,
                                                    p.stderr.decode(errors="replace").strip()))
        elif not got:
            failures.append("%s %s: no output" % (tag, case["name"]))
        elif want is not None and got != want:
            failures.append("%s %s: differs from tests/basis/expected" % (tag, case["name"]))
        else:
            print("ok   %s %s" % (tag, case["name"]))
    return failures


def main():
    home, work = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
    os.makedirs(work, exist_ok=True)
    failures = run_all(home, work, "plain")
    spaced = os.path.join(work, "ECCE home")
    if not os.path.exists(spaced):
        subprocess.run(["cmd", "/c", "mklink", "/J", spaced, home], stdout=subprocess.DEVNULL)
    if os.path.isdir(spaced):
        failures += run_all(spaced, work, "space")
        os.rmdir(spaced)              # removes the junction, not its target
    else:
        failures.append("could not make a junction with a space at " + spaced)
    for f in failures:
        print("FAIL " + f)
    print("PASSED" if not failures else "%d FAILED" % len(failures))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
