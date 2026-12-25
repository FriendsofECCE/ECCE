#!/usr/bin/env python3
"""
Unit test for JobFailureReason::extractReason (src/comm/commxt's job
monitor cleanup(), #-- Andy 2026-09-27).

Compiles tests/jobstore/testJobFailureReason.C with plain g++ against
include/ only (JobFailureReason.H has no ECCE/X11 dependencies) and runs
it against real and synthetic fixtures under fixtures/.
"""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
FIXTURES = os.path.join(HERE, "fixtures")


def main():
    out = os.path.join(HERE, "testJobFailureReason.bin")
    cmd = ["g++", "-O2", "-w", "-std=c++17",
           "-I", os.path.join(ROOT, "include"),
           os.path.join(HERE, "testJobFailureReason.C"),
           "-o", out]
    r = subprocess.run(cmd)
    if r.returncode != 0:
        print("BUILD FAILED", file=sys.stderr)
        return 1

    r = subprocess.run([out, FIXTURES])
    try:
        os.remove(out)
    except OSError:
        pass
    if r.returncode != 0:
        return r.returncode

    # JobLogDates: the date forms in a job's log block (#650)
    out = os.path.join(HERE, "testJobLogDates.bin")
    r = subprocess.run(["g++", "-O2", "-w", "-std=c++17",
                        "-I", os.path.join(ROOT, "include"),
                        os.path.join(HERE, "testJobLogDates.C"), "-o", out])
    if r.returncode != 0:
        print("BUILD FAILED", file=sys.stderr)
        return 1
    r = subprocess.run([out])
    try:
        os.remove(out)
    except OSError:
        pass
    if r.returncode != 0:
        return r.returncode

    # OutputCopyCheck: outputs copied back short or without the end line (#732)
    out = os.path.join(HERE, "testOutputCopyCheck.bin")
    r = subprocess.run(["g++", "-O2", "-w", "-std=c++17",
                        "-I", os.path.join(ROOT, "include"),
                        os.path.join(HERE, "testOutputCopyCheck.C"), "-o", out])
    if r.returncode != 0:
        print("BUILD FAILED", file=sys.stderr)
        return 1
    r = subprocess.run([out])
    try:
        os.remove(out)
    except OSError:
        pass
    if r.returncode != 0:
        return r.returncode

    # CrestCheck: warnings on a CREST run that ended normally (#831)
    out = os.path.join(HERE, "testCrestCheck.bin")
    r = subprocess.run(["g++", "-O2", "-w", "-std=c++17",
                        "-I", os.path.join(ROOT, "include"),
                        os.path.join(HERE, "testCrestCheck.C"), "-o", out])
    if r.returncode != 0:
        print("BUILD FAILED", file=sys.stderr)
        return 1
    r = subprocess.run([out, FIXTURES])
    try:
        os.remove(out)
    except OSError:
        pass
    if r.returncode != 0:
        return r.returncode

    # WireframeDepth: the wireframe's fade and its water marks (#1005)
    out = os.path.join(HERE, "testWireframeDepth.bin")
    r = subprocess.run(["g++", "-O2", "-w", "-std=c++17",
                        "-I", os.path.join(ROOT, "src", "inv", "moiv"),
                        os.path.join(HERE, "testWireframeDepth.C"), "-o", out])
    if r.returncode != 0:
        print("BUILD FAILED", file=sys.stderr)
        return 1
    r = subprocess.run([out])
    try:
        os.remove(out)
    except OSError:
        pass
    if r.returncode != 0:
        return r.returncode

    # HeldValues: Geometry Constraints against the final structure (#1514)
    out = os.path.join(HERE, "testHeldValues.bin")
    r = subprocess.run(["g++", "-O2", "-w", "-std=c++17",
                        "-I", os.path.join(ROOT, "include"),
                        os.path.join(HERE, "testHeldValues.C"), "-o", out])
    if r.returncode != 0:
        print("BUILD FAILED", file=sys.stderr)
        return 1
    r = subprocess.run([out, FIXTURES])
    try:
        os.remove(out)
    except OSError:
        pass
    if r.returncode != 0:
        return r.returncode

    # StalledRule: when a running job's silent output is called stalled (#769)
    out = os.path.join(HERE, "testStalledRule.bin")
    r = subprocess.run(["g++", "-O2", "-w", "-std=c++17",
                        "-I", os.path.join(ROOT, "include"),
                        os.path.join(HERE, "testStalledRule.C"), "-o", out])
    if r.returncode != 0:
        print("BUILD FAILED", file=sys.stderr)
        return 1
    r = subprocess.run([out])
    try:
        os.remove(out)
    except OSError:
        pass
    return r.returncode


if __name__ == "__main__":
    sys.exit(main())
