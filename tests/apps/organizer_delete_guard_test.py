#!/usr/bin/env python3
"""Organizer Delete of a folder, headless.

- A project holding a calculation whose job is running is refused with the
  calculation's own message, as Delete of that calculation is; both stay.
- A delete that fails on disk (a read-only folder) leaves the calculation's
  node in the tree and answers with the failure.

Hooks: "delete URL" (Edit > Delete answered Yes) and "treechildren URL".
Exit 77 (skip) without an install or Xvfb.
"""
import os
import re
import shutil
import stat
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps       # noqa: E402
import fixture    # noqa: E402
import run_tests  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(HERE))
PROJECT_META = os.path.join(ROOT, "tools", "screenshots", "data", "project.ecce-meta")
SRC = os.path.join(fixture.FIXTURES, "calc-water-opt")
failures = []


def check(ok, what, detail=""):
    print("%s %s%s" % ("ok   " if ok else "FAIL ", what,
                       ("\n      " + str(detail)) if (detail and not ok) else ""))
    if not ok:
        failures.append(what)
    return ok


def run(display):
    data = tempfile.mkdtemp(prefix="ecce-delguard-data-")
    work = tempfile.mkdtemp(prefix="ecce-delguard-")
    held = None
    try:
        users = os.path.join(data, "users", "local")
        folders = {}
        for name in ("proj", "held"):
            folders[name] = os.path.join(users, name)
            os.makedirs(folders[name])
            shutil.copy(PROJECT_META, os.path.join(folders[name], ".ecce-meta"))
        busy = os.path.join(folders["proj"], "busy")
        shutil.copytree(SRC, busy, symlinks=True)
        meta = os.path.join(busy, ".ecce-meta")
        text, n = re.subn(r"(?m)^(\.\t\S*ecce:state\t[^\t\n]*\t).*$",
                          lambda m: m.group(1) + "Running", open(meta).read())
        assert n == 1, meta
        with open(meta, "w") as h:
            h.write(text)
        stuck = os.path.join(folders["held"], "stuck")
        shutil.copytree(SRC, stuck, symlinks=True)
        # Nothing in it can be removed: the delete fails on disk.
        held = folders["held"]
        for d in (stuck, held):
            for dirpath, dirnames, _ in os.walk(d):
                open(os.path.join(dirpath, ".ecce-meta.lock"), "a").close()
                os.chmod(dirpath, stat.S_IRUSR | stat.S_IXUSR)
        url = lambda p: "file://" + p
        lines = [
            "delete %s" % url(folders["proj"]),
            "treechildren %s" % url(held),
            "delete %s" % url(stuck),
            "treechildren %s" % url(held),
        ]
        cmds = os.path.join(work, "commands")
        with open(cmds, "w") as h:
            h.write("\n".join(lines) + "\n")

        result = apps.run(display, "organizer", windowTimeout=60, settle=30,
                          env={"ECCE_TEST_ORGANIZER": cmds,
                               "ECCE_ORGANIZER_OPEN": url(held),
                               "ECCE_LOCAL_DATA": data})
        log = result.log or ""
        if result.crashed:
            check(False, "the Organizer ran", "CRASHED (%s)" % result.signalName)
            return

        def ans(i):
            # a line given twice: its n-th answer for its n-th place
            same = [j for j in range(i + 1) if lines[j] == lines[i]]
            answers = re.findall(r"ECCE_TEST_ORGANIZER: %s: (.*)$"
                                 % re.escape(lines[i]), log, re.M)
            return answers[len(same) - 1] if len(answers) >= len(same) else None
        r = ans(0) or ""
        if not check(ans(0) is not None, "the hooks answered", log[-1500:]):
            return
        check(r.startswith("error: ") and "submitted, running or waiting" in r,
              "Delete of a project holding a running calculation is refused", r)
        check(os.path.isdir(busy), "the running calculation is still there")
        check("stuck" in (ans(1) or ""), "the calculation is in the tree", ans(1))
        r = ans(2) or ""
        check(r.startswith("error: "), "a delete that fails says so", r)
        check(os.path.isdir(stuck), "the calculation is still on disk")
        check("stuck" in (ans(3) or ""),
              "after the failed delete its node is still in the tree", ans(3))
    finally:
        if held:
            for dirpath, dirnames, _ in os.walk(held):
                os.chmod(dirpath, stat.S_IRWXU)
        shutil.rmtree(data, ignore_errors=True)
        shutil.rmtree(work, ignore_errors=True)


def main():
    if os.geteuid() == 0:
        print("SKIP: as root a read-only folder can still be emptied")
        return 77

    def checkApp(display, name, results, verbose=False):
        run(display)
        if failures:
            results.fail("delete", "Delete guard wrong: %s" % ", ".join(failures))
    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "organizer"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
