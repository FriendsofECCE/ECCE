#!/usr/bin/env python3
"""Organizer: a drag to another project moves, on a data server too.

A drag of a calculation or folder onto another project's node is a move in
every mode: Local data, a central data server (-remote, http) and an SSH
folder, as Cut+Paste and Move to... are.  Off local disk the move is a copy
and then a delete of the original, so a calculation whose job is submitted or
running, or a folder holding one, is refused with that calculation's message
and stays where it is.

The Organizer runs once against this run's data server (the session's own
http tree, as a -remote client sees it) and once on Local data.  The hook
"server drop move SOURCE FOLDER" is the drop on FOLDER's tree node.  Exit 77
(skip) without an install, a data server or Xvfb.
"""
import os
import re
import shutil
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps       # noqa: E402
import fixture    # noqa: E402
import run_tests  # noqa: E402

failures = []


def check(ok, what, detail=""):
    print("%s %s%s" % ("ok   " if ok else "FAIL ", what,
                       ("\n      " + str(detail)) if (detail and not ok) else ""))
    if not ok:
        failures.append(what)
    return ok


def run(display, label, homeUrl, homeDir, env, args=()):
    """homeUrl: the session's home as the Organizer names it; homeDir: the
    same folder on disk."""
    work = tempfile.mkdtemp(prefix="ecce-dragmove-", dir=fixture.stateHome())
    tag = "dm%d" % os.getpid()
    src, dest, fold, held = (tag + s for s in ("src", "dest", "fold", "held"))
    U = lambda *parts: "/".join((homeUrl,) + parts)
    D = lambda *parts: os.path.join(homeDir, *parts)
    try:
        lines = ["newproject " + p for p in (src, dest, fold, held)] + [
            "newcalc %s water NWChem" % src,
            "newcalc %s busy NWChem" % src,
            "newcalc %s inner NWChem" % fold,
            "newcalc %s run NWChem" % held,
            "setstate %s running" % U(src, "busy"),
            "setstate %s running" % U(held, "run"),
            "server drop move %s %s" % (U(src, "water"), U(dest)),
            "server drop move %s %s" % (U(src, "busy"), U(dest)),
            "server drop move %s %s" % (U(fold), U(dest)),
            "server drop move %s %s" % (U(held), U(dest)),
            "treechildren %s" % U(src),
        ]
        cmds = os.path.join(work, "commands")
        with open(cmds, "w") as h:
            h.write("\n".join(lines) + "\n")
        full = {"ECCE_TEST_ORGANIZER": cmds}
        full.update(env)
        result = apps.run(display, "organizer", windowTimeout=60, settle=40,
                          args=args, env=full)
        log = result.log or ""
        if result.crashed:
            check(False, "[%s] the Organizer ran" % label,
                  "CRASHED (%s)" % result.signalName)
            return

        def ans(i):
            m = re.search(r"ECCE_TEST_ORGANIZER: %s: (.*)$" % re.escape(lines[i]),
                          log, re.M)
            return m.group(1) if m else None
        first = len(lines) - 5
        if not check(all(ans(i) is not None for i in range(len(lines))),
                     "[%s] the hooks answered" % label,
                     [(l, ans(i)) for i, l in enumerate(lines)] + [log[-1500:]]):
            return
        for i in range(first):
            check(ans(i).startswith("ok"), "[%s] %s" % (label, lines[i]), ans(i))

        r = ans(first)
        check(r == "move", "[%s] the drag of a calculation is a move" % label, r)
        check(os.path.isdir(D(dest, "water")),
              "[%s] the calculation is in the other project" % label)
        check(not os.path.exists(D(src, "water")),
              "[%s] the original is gone" % label)
        kids = (ans(len(lines) - 1) or "").split()
        check(kids[:1] == ["ok"] and "water" not in kids and "busy" in kids,
              "[%s] the original's node is gone" % label, ans(len(lines) - 1))

        r = ans(first + 1) or ""
        check("submitted or running" in r,
              "[%s] a drag of a running calculation is refused" % label, r)
        check(os.path.isdir(D(src, "busy")) and not os.path.exists(D(dest, "busy")),
              "[%s] the running calculation stayed and was not copied" % label)

        r = ans(first + 2)
        check(r == "move", "[%s] the drag of a folder is a move" % label, r)
        check(os.path.isdir(D(dest, fold, "inner")) and not os.path.exists(D(fold)),
              "[%s] the folder moved with its calculation" % label)

        r = ans(first + 3) or ""
        check("submitted or running" in r and '"run"' in r,
              "[%s] a folder holding a running calculation is refused with "
              "that calculation's message" % label, r)
        check(os.path.isdir(D(held, "run")) and not os.path.exists(D(dest, held)),
              "[%s] that folder stayed and was not copied" % label)
    finally:
        shutil.rmtree(work, ignore_errors=True)
        for p in (src, dest, fold, held):
            shutil.rmtree(D(p), ignore_errors=True)


def main():
    def checkApp(display, name, results, verbose=False):
        user = fixture.realUser()
        fixture.ensureRealUserAccount()
        home = os.path.join(fixture.stateDir(), "htdocs", "Ecce", "users", user)
        if not os.path.isdir(home):
            print("SKIP: no data server account for " + user)
            return
        auth = fixture.authFile(
            os.path.join(fixture.stateHome(), ".ECCE", "auth.pipe"), user=user)
        run(display, "server",
            "http://localhost:%d/Ecce/users/%s" % (fixture.dataserverPort(), user),
            home, {"ECCE_LOCAL_DATA": ""}, args=("-pipe", auth))
        data = tempfile.mkdtemp(prefix="ecce-dragmove-data-")
        try:
            local = os.path.join(data, "users", "local")
            os.makedirs(local)
            run(display, "local", "file://" + local, local,
                {"ECCE_LOCAL_DATA": data})
        finally:
            shutil.rmtree(data, ignore_errors=True)
        if failures:
            results.fail("dragmove", "drag move wrong: %s" % ", ".join(failures))
    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "organizer"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
