#!/usr/bin/env python3
"""Import as Calculation on a whole old run folder (headless, #1085).

A folder ECCE ran a job in has no .ecce-meta but holds a submit__<name> script
and the job store's log beside the code's input and output.  The folders are
made from stored examples, one per code: ECCE-QM (water.qmin + water.qmout)
and ORCA (benzene, two outputs of different age).  The ECCE_TEST_ORGANIZER
command `importfile <folder> <project-url>` is what the right-click item runs.

  - ECCE-QM folder: one calculation, annotated with the output's path.
  - ORCA folder with two outputs: the newest is taken and the annotation says
    so and names the one not taken.
  - A folder with a submit script and no recognised output is refused.

Exit status 77 (skip) without an install or Xvfb.
"""

import os
import shutil
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps       # noqa: E402
import run_tests  # noqa: E402
import progress_box_test as pb  # noqa: E402

EXAMPLES = os.path.abspath(os.path.join(HERE, "..", "..", "data", "client",
                                        "examples", "getting-started"))
FIXTURES = os.path.abspath(os.path.join(HERE, "..", "parsers", "fixtures"))
failures = []


def tree_has(root, needle):
    for base, _dirs, files in os.walk(root):
        for name in files:
            try:
                with open(os.path.join(base, name), "rb") as handle:
                    if needle in handle.read():
                        return True
            except OSError:
                pass
    return False


def run_folder(root, name, files):
    """A run folder: submit script and job store log, then the code's files."""
    folder = os.path.join(root, name)
    os.makedirs(folder)
    with open(os.path.join(folder, "submit__" + name), "w") as handle:
        handle.write("#!/bin/sh\n# ECCE job %s\n./eccejobmonitor\n" % name)
    with open(os.path.join(folder, "eccejobstore.log"), "w") as handle:
        handle.write("eccejobstore: job %s submitted\n" % name)
    for dest, (src, age) in files.items():
        shutil.copy(src, os.path.join(folder, dest))
        if age:
            then = time.time() - age
            os.utime(os.path.join(folder, dest), (then, then))
    return folder


def run(display):
    data = tempfile.mkdtemp(prefix="ecce-impdir-data-")
    work = tempfile.mkdtemp(prefix="ecce-impdir-")
    try:
        project = os.path.join(data, "users", "local", "imp-test")
        os.makedirs(project)
        shutil.copy(pb.PROJECT_META, os.path.join(project, ".ecce-meta"))
        qm = os.path.join(EXAMPLES, "ecceqm-water")
        orca = os.path.join(EXAMPLES, "orca-benzene")
        folders = {
            "qm": run_folder(work, "water", {
                "water.qmin": (os.path.join(qm, "water.qmin"), 0),
                "water.qmout": (os.path.join(qm, "water.qmout"), 0)}),
            "orca": run_folder(work, "bz", {
                "benzene.inp": (os.path.join(orca, "benzene.inp"), 0),
                "old.out": (os.path.join(FIXTURES, "orca", "h2o_sym.out"),
                            7200),
                "benzene.out": (os.path.join(orca, "benzene.out"), 0)}),
            "none": run_folder(work, "empty", {
                "notes.txt": (os.path.join(qm, "water.qmin"), 0)}),
        }
        url = "file://" + project
        cmds = os.path.join(work, "commands")
        with open(cmds, "w") as handle:
            for key in ("qm", "orca", "none"):
                handle.write("importfile %s %s\n" % (folders[key], url))
        answers = os.path.join(work, "answers")
        state = {}

        def wait(_display):
            end = time.time() + 300
            while time.time() < end:
                text = ""
                if os.path.exists(answers):
                    with open(answers) as handle:
                        text = handle.read()
                state["answers"] = text
                #  The answer comes before the job store has read the output.
                if text.count("importfile") >= 3 and (
                        tree_has(project, b"232.0896") or
                        ": done" not in text):
                    time.sleep(2)
                    return
                time.sleep(1)

        apps.run(display, "organizer", windowTimeout=60, settle=2,
                 inspect=wait,
                 env={"ECCE_TEST_ORGANIZER": cmds,
                      "ECCE_TEST_ORGANIZER_ANSWERS": answers,
                      "ECCE_LOCAL_DATA": data})
        lines = state.get("answers", "").splitlines()

        def answer(key):
            got = [l for l in lines if l.startswith("importfile %s " % folders[key])]
            return got[0] if got else ""

        for key in ("qm", "orca"):
            if not answer(key).endswith(": done"):
                failures.append("%s folder: %r" % (key, answer(key)))
        if answer("none").endswith(": done") or not answer("none"):
            failures.append("a folder with no output was not refused: %r"
                            % answer("none"))
        if not tree_has(project, b"Imported from " +
                        os.path.join(folders["qm"], "water.qmout").encode()):
            failures.append("ECCE-QM: output path missing from the annotation")
        taken = os.path.join(folders["orca"], "benzene.out").encode()
        if not tree_has(project, b"Imported from " + taken):
            failures.append("ORCA: the newest output was not the one imported")
        if not tree_has(project, b"232.0896"):
            failures.append("ORCA: the energy of the taken output is not stored")
        if not tree_has(project, b"not taken: old.out") and \
                not tree_has(project, b"not taken:" + b" old.out"):
            failures.append("ORCA: the annotation does not name the output "
                            "that was not taken")
        for key in ("qm", "orca", "none"):
            print("      " + answer(key))
        if not failures:
            print("ok    import as calculation of a run folder: "
                  "two codes, newest taken and said, refusal")
    finally:
        shutil.rmtree(data, ignore_errors=True)
        shutil.rmtree(work, ignore_errors=True)


def main():
    def checkApp(display, name, results, verbose=False):
        run(display)
        if failures:
            results.fail("import folder", "; ".join(failures))
    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "organizer"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
