#!/usr/bin/env python3
"""One first start of the Organizer in a fresh state, and what it imported.

    examples_arm.py OUTDIR [SET PROJECT COUNT]

Starts the Organizer in its own isolated state and Xvfb, lets its first-start
import of the `getting-started` example set (#302) finish (any other SET: the Organizer
is told `examples SET` instead), then copies the resulting project folder
(PROJECT, default Examples/Getting_Started) to OUTDIR/PROJECT and prints "ARM <seconds> <copied> <parsed>":
the import time the Organizer logged, and how many examples were copied from
a pre-parsed copy and how many were parsed.  ECCE_NO_PREPARSED=1 in the
environment forces the parse.  Used by examples_preparsed_test.py and by
tools/examples/preparse.py.  Exit 77 (skip) without an install or Xvfb.
ECCE_ARM_WAIT sets the longest wait in seconds (default 900).
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps       # noqa: E402
import isolate    # noqa: E402
import xdisplay   # noqa: E402

SKIP = 77


def propsOf(project):
    # calculations may sit in topic projects below the set's project
    found = {}
    for base, dirs, _files in os.walk(project):
        # a GROMACS run's `dynamics` task is parsed, never stored or counted
        if "Props" in dirs and os.path.basename(base) != "dynamics" \
                and "GROMACS" not in os.path.relpath(base, project).split(os.sep):
            # keyed by path: two topics may hold a calculation of one name
            found[os.path.relpath(base, project)] = sorted(
                os.listdir(os.path.join(base, "Props")))
    return found


def storing(state):
    """How many of this state's parse jobs still run.  The import returns
    before they end, and a slow parser writes nothing for longer than any
    settle time: quiet files alone would accept half a calculation."""
    listed = subprocess.run(["ps", "-axww", "-o", "args="], text=True,
                            errors="replace", stdout=subprocess.PIPE).stdout
    return sum(1 for line in listed.splitlines()
               if state in line and "/bin/eccejobstore " in line
               and not line.startswith("sh "))


def waitStable(project, count, seconds=None, seen=None):
    """The property files of all `count` calculations stopped changing and
    no parse job is left.
    SEEN gets the last calculations found and those annotated, for the
    failure message."""
    if seconds is None:
        seconds = float(os.environ.get("ECCE_ARM_WAIT") or 900)
    state0 = os.environ.get("ECCE_REALUSERHOME")
    end = time.time() + seconds
    last, stable, changed = None, 0, time.time()
    while time.time() < end:
        now = propsOf(project)
        paths = {os.path.relpath(b, project): b for b, d, _f in os.walk(project)
                 if "Props" in d and os.path.basename(b) != "dynamics"
                 and "GROMACS" not in os.path.relpath(b, project).split(os.sep)}
        def size(path):
            try:
                return os.path.getsize(path)
            except OSError:   # a temporary file written and renamed meanwhile
                return -1
        sizes = {c: [size(os.path.join(paths[c], "Props", p))
                     for p in now[c]] for c in now}
        # the notes are written after the import, one resource at a time
        def noted(path):
            try:
                return b"annotation" in open(os.path.join(path, ".ecce-meta"), "rb").read()
            except OSError:
                return False
        annotated = sum(1 for c in now if noted(paths[c]))
        if seen is not None:
            seen["found"] = sorted(now)
            seen["bare"] = sorted(c for c in now if not noted(paths[c]))
        state = (now, sizes, annotated)
        if len(now) == count and annotated == count and state == last:
            stable += 1
            if stable >= 20:
                jobs = storing(state0) if state0 else 0
                if seen is not None:
                    seen["jobs"] = jobs
                if not jobs:
                    return changed
                stable = 10
        else:
            stable = 0
            changed = time.time()
        last = state
        time.sleep(0.5)
    return None


def main():
    out = sys.argv[1]
    setId, projectName, count = (sys.argv[2:5] if len(sys.argv) >= 5
                                 else ("getting-started", "Examples/Getting_Started", "6"))
    count = int(count)
    if not os.path.exists(os.path.join(apps.WRAPPERS, "ecce-organizer")):
        print("SKIP: no ecce-organizer under %s" % apps.WRAPPERS)
        return SKIP
    if not shutil.which("Xvfb"):
        print("SKIP: no Xvfb")
        return SKIP
    settings = isolate.apply(apps.INSTALL)
    print(isolate.describe(settings))
    os.environ["ECCE_NO_REAP"] = "1"
    os.environ["GTK_THEME"] = "Adwaita"
    work = tempfile.mkdtemp(prefix="examples-arm-",
                            dir=os.environ.get("ECCE_REALUSERHOME"))
    data = os.path.join(work, "data")
    os.makedirs(os.path.join(data, "users", "local"))
    os.environ["ECCE_LOCAL_DATA"] = data
    project = os.path.join(data, "users", "local", projectName)
    ok, seen = {}, {}
    with xdisplay.Display() as display:
        subprocess.run([os.path.join(apps.INSTALL, "bin", "ecce-gateway-start")],
                       env=display.env(), timeout=180)
        # Polled from the start, so the time to the last property file is
        # not rounded up to the settle period.
        watcher = threading.Thread(
            target=lambda: ok.update(done=waitStable(project, count,
                                                     seen=seen)))
        t0 = time.time()
        watcher.start()
        try:
            env = {"ECCE_NO_EXAMPLE_IMPORT": ""}
            if setId != "getting-started":
                script = os.path.join(work, "commands")
                with open(script, "w") as handle:
                    handle.write("examples %s\n" % setId)
                env = {"ECCE_TEST_ORGANIZER": script}
            # The Organizer stays up until the property files are written:
            # a parse of a large set under load outlasts any fixed settle.
            result = apps.run(display, "organizer", windowTimeout=60, settle=20,
                              env=env, inspect=lambda _display: watcher.join())
            watcher.join()
        finally:
            subprocess.run([os.path.join(apps.INSTALL, "bin",
                                         "ecce-gateway-stop")],
                           env=display.env(), timeout=120)
    log = result.log or ""
    if result.crashed or not ok.get("done"):
        # The summary goes last: callers keep only the tail of the output.
        found = seen.get("found", [])
        topics = {}
        for c in found:
            topics[c.split(os.sep)[0]] = topics.get(c.split(os.sep)[0], 0) + 1
        print("%s\nFAIL: the first-start import did not settle: %d of %d "
              "calculations found (by topic %s), %d without their note %s; "
              "%s; parse jobs still running at the last look: %s"
              % (log[-2000:], len(found), count, topics,
                 len(seen.get("bare", [])), seen.get("bare", [])[:20],
                 "the Organizer crashed" if result.crashed
                 else "the wait ended (ECCE_ARM_WAIT)",
                 seen.get("jobs", "not looked at")))
        return 1
    took = re.findall(r"Organizer: examples %s imported in ([0-9.]+) s" % setId, log)
    copied = len(re.findall(r"Organizer: example copied:", log))
    for line in re.findall(r"Organizer: example copy failed.*", log):
        print(line)
    parsed = count - copied
    # What the user waits for: import until the last property file is written.
    shutil.rmtree(out, ignore_errors=True)
    os.makedirs(out)
    shutil.copytree(project, os.path.join(out, projectName), symlinks=True)
    print("ARM %s %.1f %d %d" % (took[-1] if took else "?",
                                 ok["done"] - t0, copied, parsed))
    shutil.rmtree(work, ignore_errors=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
