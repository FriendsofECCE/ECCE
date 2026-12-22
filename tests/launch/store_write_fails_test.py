#!/usr/bin/env python3
"""A finished job whose calculation folder cannot be written (#1479).

The job store wrote the end state once and looked at no result: the
calculation stayed "running", the store ended as after a success and its log
was removed; results that could not be written left it "completed".

Water RHF/6-31G in a local data folder through the real Launch, gensub,
eccejobmonitor and eccejobstore; the folder is changed while the job runs:

  1. the calculation's folder is read-only until after the store has given
     up: the log says why and is kept, the job is recorded for the next
     session start, and that catch-up then completes the calculation;
  2. the folder is writable again while the store still tries: completed;
  3. Props/ is read-only: unsuccessful, the reason names a property;
  4. the disk is full for the output file (/dev/full): unsuccessful, the
     reason names the file, and no part of it is left.

    tests/launch/store_write_fails_test.py [--build build-cmake] [--keep]

Exit status 77 (CTest SKIP) without the built binaries, or as root.
"""

import argparse
import glob
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import harness  # noqa: E402
from harness import say  # noqa: E402
import ecceqm_guess_test as qg  # noqa: E402  (the deck of an ECCE-QM job)

JOB_SECONDS = 10    # the job waits this long, so the folder changes under it


def until(what, seconds):
    deadline = time.time() + seconds
    while time.time() < deadline:
        got = what()
        if got:
            return got
        time.sleep(0.5)
    return what()


def storeLogs(s, name):
    """Text of the kept logs of the calculation's job store."""
    text = ""
    for path in glob.glob(os.path.join(s.state, "tmp", "**", "*%s*" % name,
                                       "eccejobstore.log"), recursive=True):
        with open(path, errors="replace") as h:
            text += h.read()
    return text


def records(s):
    return glob.glob(os.path.join(s.state, ".ECCE", "waiting", "*.job"))


def masters(s):
    """The job masters still running; a catch-up leaves their jobs alone."""
    found = []
    for pid in harness.procsUnder(s.state):
        try:
            with open("/proc/%d/cmdline" % pid, "rb") as h:
                if b"eccejobmaster" in h.read():
                    found.append(pid)
        except OSError:
            pass
    return found


def start(s, work, base, name, retry):
    """Launch the job; its calculation folder once it is running."""
    say("--- %s" % name)
    rundir = os.path.join(base, name)
    os.makedirs(rundir)
    url, out = s.create(name, "ecceqm_es", qg.makeDeck(work, name, "h2o", 1, False),
                        "ecceqm.qmin", rundir)
    if not s.check(url is not None, "%s created" % name):
        say(out)
        return None, None
    rc, out = s.driver("launch", url, extra={"ECCE_STORE_RETRY_SECONDS": str(retry)})
    if not s.check(rc == 0, "%s launched" % name):
        say(out)
        return None, None
    state = s.waitState(url, seconds=60, want=("running", "completed"))
    if not s.check(state == "running", "%s is running (last: %s)" % (name, state)):
        return None, None
    return url, qg.calcDir(s, url)


def reasonWith(s, url, text):
    until(lambda: text in s.reason_of(url), 15)     # written after the state
    return s.reason_of(url)


def cannotWriteState(s, work, base):
    url, calc = start(s, work, base, "stateheld", 3)
    if not url:
        return
    os.chmod(calc, 0o555)
    try:
        until(lambda: "eccejobstore exit" in storeLogs(s, "stateheld"), 90)
        log = storeLogs(s, "stateheld")
        s.check("could not be stored" in log and "was not stored" in log,
                "the kept store log says that the state was not stored")
        s.check(".ecce-meta" in log, "and which file could not be written")
        s.check(len(records(s)) == 1, "the job is recorded for the next session start")
        s.check(s.state_of(url) == "running", "the calculation keeps its earlier state")
    finally:
        os.chmod(calc, 0o755)
    until(lambda: not masters(s), 15)
    rc, out = s.driver("catchup")
    state = s.waitState(url, seconds=120)
    if not s.check(state == "completed", "the catch-up completes it (last: %s)" % state):
        say(out)
    until(lambda: not records(s), 15)
    s.check(not records(s), "and the record is gone")


def writableInTime(s, work, base):
    url, calc = start(s, work, base, "stateretry", 60)
    if not url:
        return
    os.chmod(calc, 0o555)
    try:
        s.check(until(lambda: "trying again" in storeLogs(s, "stateretry"), 90),
                "the store tries again")
    finally:
        os.chmod(calc, 0o755)
    state = s.waitState(url, seconds=60)
    s.check(state == "completed", "completed once it is writable (last: %s)" % state)
    s.check("stored at try" in s.run_log(url), "the run log says it took more than one try")


def cannotWriteProps(s, work, base):
    url, calc = start(s, work, base, "propsheld", 3)
    if not url:
        return
    props = os.path.join(calc, "Props")
    os.makedirs(props, exist_ok=True)
    os.chmod(props, 0o555)
    try:
        state = s.waitState(url, seconds=120)
        s.check(state == "unsuccessful", "unsuccessful, not completed (last: %s)" % state)
        why = reasonWith(s, url, "property")
        s.check("could not be saved" in why and "property" in why,
                "the reason names the property (%s)" % why)
        s.check("Property not stored" in s.run_log(url), "and the run log each one")
    finally:
        os.chmod(props, 0o755)


def diskFull(s, work, base):
    if not os.path.exists("/dev/full"):
        say("--- diskfull: no /dev/full here, not run")
        return
    url, calc = start(s, work, base, "diskfull", 3)
    if not url:
        return
    out = os.path.join(calc, "Outputs", "ecceqm.qmout")
    if os.path.lexists(out):
        os.unlink(out)
    os.symlink("/dev/full", out)
    state = s.waitState(url, seconds=120)
    s.check(state == "unsuccessful", "unsuccessful, not completed (last: %s)" % state)
    why = reasonWith(s, url, "ecceqm.qmout")
    s.check("could not be saved" in why and "ecceqm.qmout" in why,
            "the reason names the file (%s)" % why)
    # The store writes this file twice (primary and parse output), so a link
    # that the first try removed would let the second one succeed.
    s.check(os.path.islink(out) and ", ecceqm.qmout (" not in why,
            "both tries met the full disk, and the file is named once")
    left = [f for f in os.listdir(os.path.dirname(out))
            if f.startswith(".ecce-meta.put.")]
    s.check(not os.path.isfile(out) and not left,
            "no part of the file is left %s" % (left or ""))


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--build", help="the build tree (default: $ECCE_TEST_BUILD, else build-cmake)")
    ap.add_argument("--keep", action="store_true")
    args = ap.parse_args()
    if os.geteuid() == 0:
        harness.skip("root writes read-only folders")
    build = harness.buildtree.find(args.build)
    qm = os.path.join(build, "src", "qm", "ecce-qm")
    harness.prerequisites(build, ())
    if not os.access(harness.buildtree.exe(qm), os.X_OK):
        harness.buildtree.missing("ecce-qm is not built (cmake -DECCE_BUILD_QM=ON)")

    s = harness.Session(build, "storefails", {}, local=True, keep=args.keep)
    slow = os.path.join(s.state, "ecce-qm")
    with open(slow, "w") as h:
        h.write("#!/bin/sh\nsleep %d\nexec '%s' \"$@\"\n" % (JOB_SECONDS, qm))
    os.chmod(slow, 0o755)
    with open(os.path.join(s.state, ".ECCE", "CONFIG.localhost"), "w") as h:
        h.write("ecce-qm: %s\nECCE-QM: %s\n" % (slow, slow))
    work = os.path.join(s.state, "decks")
    base = os.path.join(s.state, "run")
    for folder in (work, base):
        harness.shutil.rmtree(folder, ignore_errors=True)
        os.makedirs(folder)
    left = []
    try:
        if s.check(s.services(True), "services came up"):
            for case in (cannotWriteState, writableInTime, cannotWriteProps, diskFull):
                case(s, work, base)
    finally:
        left = s.stop()
    s.check(not left, "no processes left running %s" % (left or ""))
    say("")
    if s.failures:
        say("FAILED (%d): %s" % (len(s.failures), "; ".join(s.failures)))
        return 1
    say("PASSED")
    return 0


if __name__ == "__main__":
    sys.exit(main())
