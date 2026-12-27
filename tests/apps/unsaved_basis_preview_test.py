#!/usr/bin/env python3
"""
The input preview of a new ECCE-QM calculation shows the default basis set.

A calculation made by New Calculation from Selected... stores no basis set;
the editor shows the code's default and Save stores it.  Until then the
preview must be generated with the basis set shown, not fail for want of a
stored one.  Regenerate Input File before the first Save makes the deck
from the same settings.  Exit 77 (skip) without an install or Xvfb.
"""

import os
import re
import shutil
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps       # noqa: E402
import run_tests  # noqa: E402
import progress_box_test as pb  # noqa: E402
import one_process_test as op   # noqa: E402

failures = []


def check(ok, what, detail=""):
    print("%s %s%s" % ("ok   " if ok else "FAIL ", what,
                       ("\n      " + detail) if (detail and not ok) else ""))
    if not ok:
        failures.append(what)


def run(display, step="save"):
    data = tempfile.mkdtemp(prefix="ecce-newbasis-data-")
    try:
        project = os.path.join(data, "users", "local", "newbasis")
        os.makedirs(project)
        shutil.copy(pb.PROJECT_META, os.path.join(project, ".ecce-meta"))
        calc = os.path.join(project, "water-new")
        shutil.copytree(os.path.join(HERE, "..", "ecceqm", "fixtures",
                                     "h2o-geometry"), calc, symlinks=True)
        path = os.path.join(calc, ".ecce-meta")
        with open(path) as handle:
            meta = handle.read()
        with open(path, "w") as handle:
            handle.write(re.sub(r"(ecce:state\t\t)\w+", r"\1created", meta))
        os.remove(os.path.join(calc, "Parameters", "BasisSet.ecce_basisset"))
        path = os.path.join(calc, "Parameters", ".ecce-meta")
        with open(path) as handle:
            lines = [l for l in handle if not l.startswith("BasisSet.")]
        with open(path, "w") as handle:
            handle.writelines(lines)

        cmds = os.path.join(data, "commands")
        open(cmds, "w").close()

        def inspect(_display):
            for line, wait in (("start CalculationEditor file://" + calc, 30),
                               ("setup input", 8), ("setup text", 2),
                               ("setup " + step, 8), ("setup input", 4),
                               ("setup text", 2)):
                with open(cmds, "a") as handle:
                    handle.write(line + "\n")
                time.sleep(wait)

        op.setLayout(display, "normal")
        result = apps.run(display, "organizer", windowTimeout=60, settle=20,
                          env={"ECCE_ONE_PROCESS": "1",
                               "ECCE_TEST_ORGANIZER": cmds,
                               "ECCE_LOCAL_DATA": data}, inspect=inspect)
        log = result.log or ""
        texts = pb.answers(log, "setup text")
        if len(texts) < 2:
            check(False, "both previews were read", log[-3000:])
            return
        check("could not be generated" not in texts[0] and "Unsaved changes" in texts[0],
              "before the first Save the preview is generated", texts[0][:600])
        if step == "regenerate":
            said = pb.answers(log, "setup regenerate")
            check(said[:1] == ["generated"],
                  "Regenerate Input File before the first Save writes the deck",
                  str(said))
        before, after = (t.split(" || ", 1)[-1].strip() for t in texts[:2])
        check(before and before == after,
              "and it is the input that Save then writes",
              before[:800] + "\n--\n" + after[:800])
        check(not result.crashed, "no crash", str(result.signalName))
    finally:
        shutil.rmtree(data, ignore_errors=True)


def main():
    def checkApp(display, name, results, verbose=False):
        run(display)
        run(display, "regenerate")
        if failures:
            results.fail("unsaved-basis-preview", "; ".join(failures))
    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "organizer", "--budget", "600"] + \
        sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
