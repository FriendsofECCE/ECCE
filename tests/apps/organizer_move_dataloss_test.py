#!/usr/bin/env python3
"""Organizer moves and deletes that must never lose the original (headless).

Local data (Cut+Paste is a copy and then a delete of the original there):
- Delete with Yes to All does not delete a folder whose deletion is refused
  (it holds a running calculation).
- A file that cannot be read to its end, a file that cannot be read at all
  and a folder that cannot be listed: the original stays whole, and a copy
  left incomplete is not left behind.
- A running calculation ten folders down is refused as one at the top is.
- A job that starts while the copy runs keeps its calculation.
- A delete whose check afterwards cannot tell whether the calculation is
  still there keeps its node.

On this run's data server (a drag is a copy and then a delete there):
- A copy that fails half-way leaves no partial copy behind.
- A job that starts while the copy runs keeps its calculation.
- A drop onto the item's own folder or onto itself changes nothing.

Hooks: "server deleteall", "server paste cut", "server drop move", "delete",
"treechildren"; ECCE_TEST_COPY_READ_FAIL (a read error in that file) and
ECCE_TEST_RUNNING_AFTER_COPY (that job starts between the copy and the
delete).  Exit 77 (skip) without an install, Xvfb, or as root.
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


def project(path):
    os.makedirs(path)
    shutil.copy(PROJECT_META, os.path.join(path, ".ecce-meta"))


def calc(path, state=None):
    shutil.copytree(SRC, path, symlinks=True)
    if state:
        meta = os.path.join(path, ".ecce-meta")
        text, n = re.subn(r"(?m)^(\.\t\S*ecce:state\t[^\t\n]*\t).*$",
                          lambda m: m.group(1) + state, open(meta).read())
        assert n == 1, meta
        with open(meta, "w") as h:
            h.write(text)


def openAll(top):
    for dirpath, dirnames, filenames in os.walk(top):
        for d in dirnames:
            try:
                os.chmod(os.path.join(dirpath, d), stat.S_IRWXU)
            except OSError:
                pass
        for f in filenames:
            try:
                os.chmod(os.path.join(dirpath, f), stat.S_IRUSR | stat.S_IWUSR)
            except OSError:
                pass


def organizer(display, env, steps, args=()):
    """steps(say) runs while the Organizer is up; say(line) is its answer."""
    work = tempfile.mkdtemp(prefix="ecce-dataloss-", dir=fixture.stateHome())
    cmds = os.path.join(work, "commands")
    open(cmds, "w").close()
    full = {"ECCE_TEST_ORGANIZER": cmds}
    full.update(env)

    def inspect(_display):
        steps(lambda line: apps.tell(_display, cmds, line, 120) or "")
    try:
        result = apps.run(display, "organizer", windowTimeout=60, settle=20,
                          args=args, env=full, inspect=inspect)
        if result.crashed:
            check(False, "the Organizer ran", "CRASHED (%s)" % result.signalName)
    finally:
        shutil.rmtree(work, ignore_errors=True)


def local(display):
    data = tempfile.mkdtemp(prefix="ecce-dataloss-data-")
    home = os.path.join(data, "users", "local")
    D = lambda *p: os.path.join(home, *p)
    U = lambda *p: "file://" + D(*p)
    try:
        for p in ("a", "held", "src", "dest", "gone"):
            project(D(p))
        calc(D("a", "done"))
        calc(D("held", "run"), "Running")
        for name in ("trunc", "noread", "nolist", "late"):
            calc(D("src", name))
        with open(D("src", "trunc", "readfail.dat"), "w") as h:
            h.write("x" * 5000)
        with open(D("src", "noread", "secret.dat"), "w") as h:
            h.write("secret")
        os.chmod(D("src", "noread", "secret.dat"), 0)
        os.makedirs(D("src", "nolist", "sub"))
        with open(D("src", "nolist", "sub", "keep.dat"), "w") as h:
            h.write("keep")
        os.chmod(D("src", "nolist", "sub"), stat.S_IWUSR | stat.S_IXUSR)
        deep = ["deep"] + ["d%d" % i for i in range(1, 11)]
        for i in range(len(deep)):
            project(D(*deep[:i + 1]))
        calc(D(*(deep + ["run"])), "Running")
        calc(D("gone", "calc"))
        with open(D("src", "notes.txt"), "w") as h:
            h.write("notes\n" * 100)

        def steps(say):
            say("treechildren " + U("src"))
            r = say("server deleteall %s %s" % (U("a", "done"), U("held")))
            check(os.path.isdir(D("held", "run")),
                  "[local] Yes to All does not delete a refused folder", r)
            check(not os.path.exists(D("a", "done")),
                  "[local] Yes to All deleted the allowed calculation", r)

            r = say("server paste cut %s %s" % (U("dest"), U("src", "trunc")))
            f = D("src", "trunc", "readfail.dat")
            check(os.path.isfile(f) and os.path.getsize(f) == 5000,
                  "[local] a read error in the copy keeps the original whole", r)
            check(not os.path.exists(D("dest", "trunc")),
                  "[local] the incomplete copy is not left behind",
                  os.listdir(D("dest")))

            r = say("server paste cut %s %s" % (U("dest"), U("src", "noread")))
            check(os.path.isdir(D("src", "noread", "Inputs")),
                  "[local] an unreadable file keeps the original", r)
            check(not os.path.exists(D("dest", "noread")),
                  "[local] the partial copy of a failed move is removed",
                  os.listdir(D("dest")))

            r = say("server paste cut %s %s" % (U("dest"), U("src", "nolist")))
            check(os.path.isdir(D("src", "nolist", "Inputs")),
                  "[local] a folder that cannot be listed keeps the original", r)
            check(not os.path.exists(D("dest", "nolist")),
                  "[local] the copy missing that folder is not left behind",
                  os.listdir(D("dest")))

            # A plain file, not a calculation: its checked copy is compared
            # as one document, and the original goes.
            r = say("server paste cut %s %s" % (U("dest"), U("src", "notes.txt")))
            f = D("dest", "notes.txt")
            check(os.path.isfile(f) and open(f).read() == "notes\n" * 100,
                  "[local] Cut+Paste of a plain file makes the whole copy", r)
            check(not os.path.exists(D("src", "notes.txt")),
                  "[local] Cut+Paste of a plain file removes the original", r)

            r = say("server paste cut %s %s" % (U("dest"), U("deep")))
            check(os.path.isdir(D(*(deep + ["run"]))),
                  "[local] a running calculation ten folders down is refused", r)

            r = say("server paste cut %s %s" % (U("dest"), U("src", "late")))
            check(os.path.isdir(D("src", "late")),
                  "[local] a job that starts during the copy keeps its "
                  "calculation", r)
            check(not os.path.exists(D("dest", "late")),
                  "[local] the copy of a move a job stopped is removed",
                  os.listdir(D("dest")))

            # Loaded into the tree (and its resource into the pool) first:
            # unreadable, it could not be found at all.
            say("select " + U("gone", "calc"))
            os.chmod(D("gone"), stat.S_IRUSR)
            r = say("delete " + U("gone", "calc"))
            os.chmod(D("gone"), stat.S_IRWXU)
            check(r.startswith("error: delete failed"),
                  "[local] a delete that cannot be checked says it failed "
                  "(its node is kept)", "delete: %s" % r)

        organizer(display, {"ECCE_LOCAL_DATA": data,
                            "ECCE_TEST_COPY_READ_FAIL": "readfail.dat",
                            "ECCE_TEST_RUNNING_AFTER_COPY": U("src", "late")},
                  steps)
    finally:
        openAll(data)
        shutil.rmtree(data, ignore_errors=True)


def server(display):
    user = fixture.realUser()
    fixture.ensureRealUserAccount()
    homeDir = os.path.join(fixture.stateDir(), "htdocs", "Ecce", "users", user)
    if not os.path.isdir(homeDir):
        print("SKIP [server]: no data server account for " + user)
        return
    homeUrl = "http://localhost:%d/Ecce/users/%s" % (fixture.dataserverPort(), user)
    auth = fixture.authFile(
        os.path.join(fixture.stateHome(), ".ECCE", "auth.pipe"), user=user)
    tag = "dl%d" % os.getpid()
    src, dest, fold = (tag + s for s in ("src", "dest", "fold"))
    U = lambda *p: "/".join((homeUrl,) + p)
    D = lambda *p: os.path.join(homeDir, *p)
    try:
        def steps(say):
            for p in (src, dest, fold):
                say("newproject " + p)
            for name in ("noread", "late", "water"):
                say("newcalc %s %s NWChem" % (src, name))
            with open(D(src, "noread", "secret.dat"), "w") as h:
                h.write("secret")
            os.chmod(D(src, "noread", "secret.dat"), 0)

            r = say("server drop move %s %s" % (U(src, "noread"), U(dest)))
            check(os.path.isfile(D(src, "noread", "secret.dat")),
                  "[server] a failed copy keeps the original", r)
            check(not os.path.exists(D(dest, "noread")),
                  "[server] the partial copy of a failed move is removed",
                  "%s; %s" % (r, os.listdir(D(dest))))

            r = say("server drop move %s %s" % (U(src, "late"), U(dest)))
            check(os.path.isdir(D(src, "late")),
                  "[server] a job that starts during the copy keeps its "
                  "calculation", r)

            before = sorted(os.listdir(D(src)))
            r = say("server drop move %s %s" % (U(src, "water"), U(src)))
            check(sorted(os.listdir(D(src))) == before,
                  "[server] a drop onto its own folder changes nothing",
                  "%s; %s -> %s" % (r, before, sorted(os.listdir(D(src)))))
            r = say("server drop move %s %s" % (U(fold), U(fold)))
            check(os.path.isdir(D(fold)) and not os.path.exists(D(fold, fold)),
                  "[server] a drop onto itself changes nothing", r)

        organizer(display, {"ECCE_LOCAL_DATA": "",
                            "ECCE_TEST_RUNNING_AFTER_COPY": U(src, "late")},
                  steps, args=("-pipe", auth))
    finally:
        openAll(D(src))
        for p in (src, dest, fold):
            shutil.rmtree(D(p), ignore_errors=True)


def main():
    if os.geteuid() == 0:
        print("SKIP: as root every file can be read and removed")
        return 77

    def checkApp(display, name, results, verbose=False):
        local(display)
        server(display)
        if failures:
            results.fail("dataloss", "data lost: %s" % ", ".join(failures))
    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "organizer"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
