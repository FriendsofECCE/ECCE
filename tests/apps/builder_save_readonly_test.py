#!/usr/bin/env python3
"""
A save from the Builder never touches a read-only calculation (#1138).

  finished   a stored run is opened and the `save` hook (Builder::doSave(),
             past the disabled menu) runs: state, structure and output files
             stay as they were, and the refusal is reported.
  editable   a fresh Duplicate still saves an added atom.
  submitted  a Duplicate edited in the Builder and submitted before the save:
             refused as well, and the edit stays marked as unsaved.

Driven as builder_dirty_scope_test.py.  Exit 77 (skip) without an install
or Xvfb.
"""

import hashlib
import os
import re
import shutil
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(os.path.dirname(HERE), "releaseround"))

import run_round as rr    # noqa: E402
import run_tests          # noqa: E402

failures = []


checked = []
# The scenarios below; a run that reports fewer checks than this skipped some.
EXPECTED_CHECKS = 7


def check(ok, what, detail=""):
    ok = bool(ok)
    checked.append(what)
    print("%-5s %s" % ("ok" if ok else "FAIL", what), flush=True)
    if not ok:
        failures.append(what)
        if detail:
            print("      " + detail[-1500:], flush=True)
    return ok


def contents(calc):
    """Digest of every file of the calculation but the metadata, which a
    viewed calculation may update (its reviewed flag)."""
    found = {}
    for root, _dirs, files in os.walk(calc):
        for name in files:
            if name.startswith(".ecce-meta"):
                continue
            path = os.path.join(root, name)
            with open(path, "rb") as h:
                found[os.path.relpath(path, calc)] = hashlib.sha1(h.read()).hexdigest()
    return found


def state(calc):
    return rr.readMeta(calc).get("state")


def setState(calc, value):
    path = os.path.join(calc, ".ecce-meta")
    text = open(path).read()
    text, n = re.subn(r"(ecce:state\t+)\S[^\n]*", r"\g<1>" + value, text)
    with open(path, "w") as h:
        h.write(text)
    return n == 1


def waitLines(org, since, pattern, count, timeout=150):
    end = time.time() + timeout
    while time.time() < end:
        got = re.findall(pattern, org.logText(since))
        if len(got) >= count:
            return got
        time.sleep(0.5)
    return re.findall(pattern, org.logText(since))


def checkReadOnly(display):
    import one_process_test as op
    op.setLayout(display, "normal")
    root = tempfile.mkdtemp(prefix="ecce-readonly-")
    r = rr.Round(display, root)
    org = r.org("readonly")
    dirty = r"BUILDER: dirty=(\d) save_enabled=(\d)"
    try:
        ans, _ = org.start()
        a = org.send("examples", 300) or ""
        calcs = rr.calcsUnder(rr.urlPath(a.split()[1], r.data)) \
            if a.startswith("ok ") else []
        done = [c for c in calcs if c[0].endswith("Getting_Started/ammonia")]
        if not check(done and done[0][2] not in ("Created", "Ready", "?"), "a finished example calculation",
                     "examples: %r startup: %r" % (a, ans)):
            return
        r.home(org)
        run = done[0][0]

        def open_(calc, lines):
            mark = org.mark()
            org.builderScript(lines)
            org.send("start Builder file://" + calc)
            org.waitTool()
            return mark

        def dup():
            before = set(c[0] for c in rr.calcsUnder(rr.urlPath(r.project)))
            org.send("server paste copy %s file://%s" % (r.project, run), 120)
            pasted = [c[0] for c in rr.calcsUnder(rr.urlPath(r.project))
                      if c[0] not in before]
            org.send("duplicate file://" + pasted[0], 120)
            return [c[0] for c in rr.calcsUnder(rr.urlPath(r.project))
                    if c[0] not in before and c[0] not in pasted][0]

        # finished
        was, files = state(run), contents(run)
        mark = open_(run, ["wait 12000", "savestate", "save", "wait 2000", "savestate"])
        got = waitLines(org, mark, dirty, 2)
        check(got == [("0", "0")] * 2 and state(run) == was and contents(run) == files,
              "saving a finished calculation changes nothing",
              "savestate=%s state %s -> %s, files changed: %s"
              % (got, was, state(run), contents(run) != files))
        check("save refused, the calculation is read-only" in org.logText(mark),
              "the refusal is reported", org.logText(mark))
        org.closeTab("Builder")

        # editable
        calc = dup()
        files = contents(calc)
        mark = open_(calc, ["wait 5000", "add C Tetrahedral 8 0 0", "wait 500",
                            "savestate", "save", "wait 2000", "savestate"])
        got = waitLines(org, mark, dirty, 2)
        check([g[0] for g in got] == ["1", "0"] and state(calc) == "Created"
              and contents(calc) != files,
              "an editable calculation still saves",
              "savestate=%s state=%s" % (got, state(calc)))
        org.closeTab("Builder")

        # submitted after the edit
        calc = dup()
        mark = open_(calc, ["wait 5000", "add C Tetrahedral 8 0 0", "wait 500",
                            "savestate", "wait 6000", "save", "wait 2000", "savestate"])
        waitLines(org, mark, dirty, 1)
        check(setState(calc, "Submitted"), "state set to Submitted")
        files = contents(calc)
        got = waitLines(org, mark, dirty, 2)
        check(state(calc) == "Submitted" and contents(calc) == files,
              "a calculation submitted after the edit is not saved over",
              "savestate=%s state=%s" % (got, state(calc)))
        check([g[0] for g in got] == ["1", "1"], "its edit is still marked unsaved",
              "savestate=%s" % got)
    finally:
        org.quit()
        org.kill()
        shutil.rmtree(root, ignore_errors=True)


def main():
    def checkApp(display, name, results, verbose=False):
        checkReadOnly(display)
        if len(checked) < EXPECTED_CHECKS and not failures:
            failures.append("only %d of %d checks ran" % (len(checked), EXPECTED_CHECKS))
        if failures:
            results.fail("builder_save_readonly", "; ".join(failures))
    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "organizer", "--budget", "1800"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
