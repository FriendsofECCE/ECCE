#!/usr/bin/env python3
"""The project table while its calculations are deleted and replaced, headless.

The pool deletes the object of a removed calculation at once; the table still
shows its row until it is filled again.  Everything that reads the rows in
between (selecting, painting, the automatic reload, which keeps the cursor and
the selection) must leave such a row alone.  glibc overwrites freed memory
here (MALLOC_PERTURB_), so a read of a deleted object fails every time.
Exit 77 (skip) without an install or Xvfb.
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
import fixture    # noqa: E402
import run_tests  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(HERE))
PROJECT_META = os.path.join(ROOT, "tools", "screenshots", "data", "project.ecce-meta")
SRC = os.path.join(fixture.FIXTURES, "calc-water-opt")
NAMES = ["c1", "c2", "c3", "c4"]


class NoAnswer(Exception):
    pass


def waitFor(ready, seconds):
    limit = time.time() + seconds
    while not ready():
        if time.time() > limit:
            return False
        time.sleep(0.05)
    return True


def case(display, results):
    results.checks += 1
    bad = []
    data = tempfile.mkdtemp(prefix="ecce-trem-data-")
    project = os.path.join(data, "users", "local", "trem")
    os.makedirs(project)
    shutil.copy(PROJECT_META, os.path.join(project, ".ecce-meta"))
    for name in NAMES:
        shutil.copytree(SRC, os.path.join(project, name), symlinks=True)
    url = "file://" + project
    cmds = os.path.join(data, "commands")
    open(cmds, "w").close()

    def ask(display, line):
        """The hook's answer to one command."""
        head = "ECCE_TEST_ORGANIZER: %s: " % line

        def answers():
            return [l[len(head):] for l in display.appLog().split("\n")[:-1]
                    if l.startswith(head)]
        before = len(answers())
        with open(cmds, "a") as handle:
            handle.write(line + "\n")
        if not waitFor(lambda: len(answers()) > before, 30):
            raise NoAnswer(line.split()[0])
        return answers()[before]

    def names(answer):
        return re.findall(r"/trem/(\w+)", answer)

    def drive(display):
        try:
            steps(display)
        except NoAnswer as command:
            bad.append("no answer to %s" % command)

    def steps(display):
        if not waitFor(lambda: len(names(ask(display, "tableclick 0"))) == 1, 40):
            bad.append("the table did not open")
            return

        def expect(what, line, want):
            answer = ask(display, line)
            if names(answer) != want:
                bad.append("%s: got %r, want %s" % (what, answer, want))

        def shown():
            """The calculations of the table's rows; "-" for a removed one."""
            rows = [ask(display, "tablerow %d" % row).split() for row in range(4)]
            return sorted(os.path.basename(r[3]) for r in rows if len(r) > 3)

        # Deleted behind the table; the cursor is on it.
        gone = names(ask(display, "tableclick 0"))
        rest = [n for n in NAMES if n not in gone]
        if not (ask(display, "delete %s/%s" % (url, gone[0]))).startswith("ok"):
            bad.append("%s was not deleted" % gone[0])
        expect("select beside a removed row", "tableselect %s/%s" % (url, rest[1]),
               [rest[1]])
        expect("select the removed row", "tableselect %s/%s" % (url, gone[0]), [])
        if not waitFor(lambda: shown() == rest, 40):
            bad.append("after a deletion the table shows %s, want %s" % (shown(), rest))

        # Deleted and put back under the same name: the row stays selected.
        same = names(ask(display, "tableclick 0"))
        ask(display, "delete %s/%s" % (url, same[0]))
        shutil.copytree(SRC, os.path.join(project, same[0]), symlinks=True)
        if not waitFor(lambda: shown() == rest, 40):
            bad.append("after a replacement the table shows %s, want %s" % (shown(), rest))
        expect("the replaced calculation", "tableselected x", same)

    try:
        result = apps.run(display, "organizer", windowTimeout=60, settle=5,
                          env={"ECCE_TEST_ORGANIZER": cmds,
                               "ECCE_ORGANIZER_OPEN": url,
                               "ECCE_LOCAL_DATA": data,
                               "MALLOC_PERTURB_": "165"}, inspect=drive)
        if result.crashed or result.returncode in (134, 139):
            bad.insert(0, "the Organizer crashed (%s)" % (result.note or result.signalName or
                                                               "status %s" % result.returncode))
        if bad:
            results.fail("removed rows", "; ".join(bad))
            print(run_tests._tail(result.log or "", 25))
    finally:
        shutil.rmtree(data, ignore_errors=True)


def main():
    def checkApp(display, name, results, verbose=False):
        case(display, results)
    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "organizer"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
