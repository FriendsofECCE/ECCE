#!/usr/bin/env python3
"""A finished job's output file that cannot be copied back is named.

A stand-in for CP2K ends normally and leaves a cube file that may not be
read, so the copy ends there, as it does when a connection drops. The
calculation must not become Complete without a word: the reason names the
cube file, and the main output, which did arrive, is stored.
A job whose files all arrive is Complete, also when an output's name
occurs in the run folder's path and a cube file's name holds a space.

    tests/launch/copy_back_short_test.py [--build build-cmake] [--keep]

Exit status 77 (CTest SKIP) without the built binaries, or as root.
"""

import argparse
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import harness  # noqa: E402
from harness import say  # noqa: E402

CODE = r"""#!/bin/sh
echo ' **** **** ******  **  PROGRAM STARTED AT  2026-01-01 00:00:00.000'
echo ' ENERGY| Total FORCE_EVAL ( QS ) energy [a.u.]:   -17.123456789012345'
echo '  **** **** ******  **  PROGRAM ENDED AT   2026-01-01 00:00:01.000'
case "$PWD" in
  *unreadable*) echo density > a.cube; echo density > z.cube; chmod 000 a.cube ;;
  *again*) echo density > 'my density.cube' ;;
  *) echo density > a.cube ;;
esac
exit 0
"""


ORCA = """#!/bin/sh
echo '                                 * O   R   C   A *'
echo orbitals > orca.orcain.gbw
echo '                             ****ORCA TERMINATED NORMALLY****'
"""


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", help="the build tree (default: $ECCE_TEST_BUILD, else build-cmake)")
    ap.add_argument("--keep", action="store_true")
    args = ap.parse_args()
    build = harness.buildtree.find(args.build)
    if os.geteuid() == 0:
        harness.skip("root reads every file")
    harness.prerequisites(build, ())
    s = harness.Session(build, "copy-back-short",
                        {"CP2K": "/bin/true", "ORCA": "/bin/true"},
                        local=True, keep=args.keep)
    code = os.path.join(s.state, "cp2k-standin")
    with open(code, "w") as h:
        h.write(CODE)
    os.chmod(code, 0o755)
    orca = os.path.join(s.state, "orca-standin")
    with open(orca, "w") as h:
        h.write(ORCA)
    os.chmod(orca, 0o755)
    s.registerMachine("localhost", "Shell", {"CP2K": code, "ORCA": orca})
    orcaDeck = os.path.join(s.state, "a.orcain")
    with open(orcaDeck, "w") as h:
        h.write("! HF STO-3G\n* xyz 0 1\nHe 0 0 0\n*\n")
    deck = os.path.join(s.state, "a.cp2kin")
    with open(deck, "w") as h:
        h.write("&GLOBAL\n  RUN_TYPE ENERGY\n&END GLOBAL\n")
    try:
        if not s.check(s.services(True), "services came up"):
            return 1

        def job(name, template="cp2k_es", deck=deck, main="cp2k.cp2kin"):
            runs = os.path.join(s.state, "run")
            os.makedirs(runs, exist_ok=True)
            url, out = s.create(name, template, deck, main, runs,
                                extra=("procs=1", "queue=normal", "nodes=1",
                                       "wall=0 1:0"))
            if not s.check(url is not None, "%s created" % name):
                say(out)
                return "", "", []
            rc, out = s.launch(url)
            s.check(rc == 0, "%s launched" % name)
            state = s.waitState(url, seconds=180)
            time.sleep(3)
            folder = os.path.join(url[len("file://"):], "Outputs")
            return state, s.reason_of(url), \
                sorted(os.listdir(folder)) if os.path.isdir(folder) else []

        state, why, files = job("whole")
        s.check(state == "completed" and "a.cube" in files,
                "a whole copy is Complete (%s %s %s)" % (state, why, files))
        state, why, files = job("spaces again")
        s.check(state == "completed" and "my density.cube" in files,
                "a name with a space is stored (%s %s %s)" % (state, why, files))
        state, why, files = job("orca.orcaout orca.orcain.gbw", "orca_es", orcaDeck,
                                "orca.orcain")
        s.check(state == "completed" and "orca.orcaout" in files and
                "orca.orcain.gbw" in files,
                "output named like its folder is stored (%s %s %s)" %
                (state, why, files))
        # The live copy also stores the main output, so ask the copy's report.
        log = ""
        for top, _, names in os.walk(os.path.join(s.state, "localdata")):
            if "orca.orcaout" in top and "eccejobstorelog.ecce_run_log" in names:
                with open(os.path.join(top, "eccejobstorelog.ecce_run_log"),
                          errors="replace") as h:
                    log = h.read()
        s.check("orca.orcaout: orca.orcaout" in log and
                "orca.orcain.gbw: orca.orcain.gbw" in log,
                "both were copied when the job ended")
        state, why, files = job("unreadable")
        s.check(state == "unsuccessful", "not Complete (%s)" % state)
        s.check("a.cube" in why, "the reason names the file (%s)" % why)
        s.check("cp2k.cp2kout" in files and "z.cube" in files,
                "what arrived is stored (%s)" % files)
        s.check("a.cube" not in files, "the missing file is not")
    finally:
        left = s.stop()
        s.check(not left, "no process left %s" % (left or ""))
    say("FAILED" if s.failures else "PASSED")
    return 1 if s.failures else 0


if __name__ == "__main__":
    sys.exit(main())
