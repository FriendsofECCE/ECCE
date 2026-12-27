#!/usr/bin/env python3
"""CP2K NEB / CI-NEB (#591): cp2k.bandpath turns the last frame of every
replica file into the IRC Path panel's keys.

The fixture is CP2K 2025.1's own files from a CI-NEB of NH3 inversion (five
replicas).  The expected energies are read from CP2K's <project>-1.ener, a file
the reader never opens, and the structures from the xyz files with a pattern
of their own.

    tests/parsers/cp2k_neb_test.py
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
FIX = os.path.join(HERE, "fixtures", "cp2k", "neb_nh3")
failures = []


def check(ok, what):
    print("  %s %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        failures.append(what)


def records(text):
    return [r for r in text.split("END\n") if r.strip()]


def run(work):
    with open(os.path.join(work, "cp2k.cp2kout")) as f:
        p = subprocess.run([sys.executable, "-I", os.path.join(REPO, "scripts/parsers/cp2k.wholeout"), ".", "Transition State (NEB-CI)"],
                           stdin=f, capture_output=True, text=True, cwd=work)
    return p.stdout


def main():
    desc = open(os.path.join(REPO, "scripts/parsers/cp2k.desc")).read()
    check(re.search(r"\[IRCCOORD\]\[IRCENERGY\]\[IRCGEOM\][^\n]*\nScript=cp2k.wholeout\nFile=cp2k.cp2kout", desc) is not None,
          "cp2k.desc starts the reader as a File= entry")
    work = tempfile.mkdtemp(prefix="ecce-cp2kneb-")
    try:
        for name in os.listdir(FIX):
            shutil.copy(os.path.join(FIX, name), work)
        recs = records(run(work))
        keys = [re.match(r"key: (\w+)", r)[1] for r in recs]
        check(keys[:2] == ["IRCCOORD", "IRCENERGY"] and keys[2:] == ["IRCGEOM"] * 5,
              "one coordinate, one energy and five structure records: %s" % keys)
        last = open(os.path.join(FIX, "nh3-1.ener")).read().splitlines()[-1].split()
        want = [float(v) for v in last[1:6]]
        energy = [float(v) for v in recs[1].split("values: \n")[1].split("\nunits")[0].split()]
        check(len(energy) == 5 and all(abs(a - b) < 1e-8 for a, b in zip(energy, want)),
              "energies are the last row of CP2K's .ener: %s" % energy)
        check("\n0\n1\n2\n3\n4\n" in recs[0], "image numbers run 0 to 4, ends included")
        for n in range(1, 6):
            frame = open(os.path.join(FIX, "nh3-pos-Replica_nr_%d-1.xyz" % n)).read().split("i = ")[-1].splitlines()[1:5]
            got = recs[2 + n - 1].split("values:\n")[1].split()
            check(got == " ".join(" ".join(l.split()[1:]) for l in frame).split(), "replica %d structure is its last frame" % n)
        first = run(work)
        name = os.path.join(work, "nh3-pos-Replica_nr_%d-%d.xyz")
        # One replica a step ahead, cut short: the band is the step all have.
        kept = open(name % (2, 1)).read()
        cut = "       4\n i =     9999, E =       -1.0000000000\n  N         4.0000000000        4.0000000000        4.2000000000\n"
        open(name % (2, 1), "w").write(kept + cut)
        check(run(work) == first, "an unfinished frame of one replica is left out")
        open(name % (2, 1), "w").write(kept + cut + "".join("  H  %d.0 0.0 0.0\n" % i for i in range(3)))
        check(run(work) == first, "a step the other replicas have not reached is left out")
        open(name % (2, 1), "w").write(kept)
        # The run begun again in the same files: its first step replaces the
        # band only when every replica has it; the old step 0 is another run's.
        old = [open(name % (n, 1)).read() for n in range(1, 6)]
        again = "       4\n i =        0, E =       -9.%d000000000\n" + "".join("  H  %d.0 0.0 0.0\n" % i for i in range(4))
        for n in range(1, 6):
            text = again % n
            open(name % (n, 1), "w").write(old[n - 1] + (text if n < 5 else text[:text.index("  H")]))
        check(run(work) == first, "a restart one replica has only begun leaves the band of the run before")
        open(name % (5, 1), "w").write(old[4] + again % 5)
        check("\n-9.1000000000\n-9.2000000000\n-9.3000000000\n-9.4000000000\n-9.5000000000\n" in run(work),
              "complete, the restarted band counts")
        for n in range(1, 6):
            open(name % (n, 1), "w").write(old[n - 1])
        # A second run with fewer replicas: never a band of both.
        for n in range(1, 4):
            shutil.copy(name % (n, 1), name % (n, 2))
        check(run(work) == "", "replicas of two runs do not make a band")
        for n in range(4, 6):
            shutil.copy(name % (n, 1), name % (n, 2))
        check(run(work) == first, "a complete second run does")
        shutil.rmtree(work)
        work = tempfile.mkdtemp(prefix="ecce-cp2kneb-")
        shutil.copy(os.path.join(FIX, "cp2k.cp2kout"), work)
        check(run(work) == "", "a run with no replica files gives nothing")
    finally:
        shutil.rmtree(work, ignore_errors=True)
    print("FAILED: %s" % failures if failures else "all ok")
    return 1 if failures else 0


sys.exit(main())
