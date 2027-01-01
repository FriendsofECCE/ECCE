#!/usr/bin/env python3
"""Cancel while a large output is imported (#628), in the Organizer and in the
Builder: nothing half-made stays in the project, the window answers, the work
that ends later touches nothing, and a file of the same name can be imported again.
The same when the window is closed instead, and by a program started afresh.

import_cancel_test.py organizer|builder"""
import glob
import gzip
import os
import re
import shutil
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps       # noqa: E402
import checks     # noqa: E402
import organizer_stalls_test as stalls   # noqa: E402

check = checks.Checks(30, "import cancelled")
SCAN = os.path.join(HERE, "..", "..", "data", "client", "examples", "computational",
                    "h2-dissociation", "orca-h2_ccsd_scan", "h2_ccsd_scan.out.gz")
NAME = "cancelled_scan.out"
# Copies of the scan in one output.  The Cancel window shows only after 1 s of
# one read; the ORCA script takes about 0.5 s per copy on beryllium, so 8 keep
# it reading for some seconds without making every import of the test long.
COPIES = 8
LIMIT = 2.5     # s the window may stand still


def until(condition, seconds):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        if condition():
            return True
        time.sleep(0.1)
    return bool(condition())


def children(project):
    return sorted(n for n in os.listdir(project)
                  if not n.startswith(".") and os.path.isdir(os.path.join(project, n)))


def text(path):
    try:
        with open(path) as h:
            return h.read()
    except OSError:
        return ""


def readers():
    """The processes that read the output for an import."""
    listed = subprocess.run(["ps", "-eo", "args"], stdout=subprocess.PIPE, text=True,
                            errors="replace").stdout
    return [line for line in listed.splitlines()
            if NAME in line and ("grep" in line or ".expt" in line)
            and "import_cancel_test" not in line]


def scripts():
    return [line for line in readers() if "grep" not in line]


PRESSED = "BUILDER: Cancel pressed"


def importLines(log):
    """The Builder's own account of its last imports."""
    return " | ".join([line for line in log.splitlines()
                       if PRESSED in line or "BUILDER: import ended" in line
                       or "BUILDER: message" in line
                       or re.search(r"ECCE_BUILDER_SCRIPT: (importcalc|cancelwait|importend)", line)][-8:])


def jobFolders():
    """The import's folders, in TempStorage's <tmp>/ecce_<user>/jobs only.
    A walk of all of $TMPDIR took over 90 s on a cold disk: the Builder's
    `shot go1` timed out meanwhile and began the import before the test."""
    tops = {os.environ.get("ECCE_TMPDIR") or os.environ.get("TMPDIR") or "/tmp", "/tmp"}
    found = [path for top in tops for path in glob.glob(os.path.join(top, "ecce_*", "jobs", "*"))
             if NAME[:-4] in os.path.basename(path) and "__" in os.path.basename(path)]
    return sorted(set(found))


class OrganizerWay(object):
    def __init__(self, org, project, output):
        self.org, self.project = org, project
        self.line = "importfile %s file://%s" % (output, project)

    def begin(self):
        with open(self.org.path("commands"), "a") as h:
            h.write(self.line + "\n")

    def cancel(self):
        return until(lambda: self.org.command("cancelwait") == "pressed", 60)

    def end(self):
        """The import's own answer."""
        self.org.seen += 1
        rows = lambda: open(self.org.path("answers")).read().splitlines()
        if not until(lambda: len(rows()) >= self.org.seen, 180):
            return "no answer"
        return rows()[self.org.seen - 1].split(": ", 1)[-1]

    def answers(self):
        return self.org.command("treechildren file://" + self.project, 10)


class BuilderWay(object):
    """The script stands still at each `shot`, so the test sets the pace."""
    SCRIPT = ("shot go1\nimportcalc %(f)s\nshot cancel1\ncancelwait\nimportend\nshot end1\n"
              "shot go2\nimportcalc %(f)s\nshot cancel2\ncancelwait\nimportend\nshot end2\n"
              "shot go3\nimportcalc %(f)s\nimportend\nshot end3\n"
              # A shot waits 90 s at most, and leaving deletes an unsaved import.
              + "".join("shot leave%d\n" % i for i in range(5)) + "quit\n")

    def __init__(self, org, output):
        self.org, self.round = org, 0
        with open(org.path("commands"), "w") as h:
            h.write(self.SCRIPT % {"f": output})

    def reached(self, name, seconds=180):
        return until(lambda: os.path.exists(self.org.path(name + ".ready")), seconds)

    def go(self, name):
        self.reached(name)
        open(self.org.path(name + ".go"), "w").close()

    def begin(self):
        self.round += 1
        self.go("go%d" % self.round)

    def cancel(self):
        self.go("cancel%d" % self.round)
        return self.reached("end%d" % self.round, 60)

    def end(self):
        name = "end%d" % self.round
        if not self.reached(name):
            return "no answer"
        self.go(name)
        return "done" if self.round == 3 else "cancelled"

    def answers(self):
        return "ok" if self.reached("go3", 10) else "no answer"


def closeWhileReading(display, project, output, work, stage):
    """The program's window goes while the import reads the output."""
    program = PROGRAM
    folder = os.path.join(work, "close-" + stage)
    os.makedirs(folder)
    org = stalls.Organizer(folder)
    open(org.path("commands"), "w").close()
    before = children(project)
    env = {"MALLOC_PERTURB_": "165"}
    if program == "organizer":
        way = OrganizerWay(org, project, output)
        env.update({"ECCE_TEST_ORGANIZER": org.path("commands"),
                    "ECCE_TEST_ORGANIZER_ANSWERS": org.path("answers")})
    else:
        way = BuilderWay(org, output)
        with open(org.path("commands"), "w") as h:
            h.write("shot go1\nimportcalc %s\nshot cancel1\nquit\n" % output)
        env["ECCE_BUILDER_SCRIPT"] = org.path("commands")
    seen = []

    def close():
        """Once, when the window is up; apps.run then watches for the end."""
        if seen:
            return False
        if program == "organizer":
            way.answers()
        way.begin()
        seen.append(until(readers if stage == "first" else scripts, 60))
        if program == "organizer":
            with open(org.path("commands"), "a") as h:
                h.write("endin 100\n")
        else:
            way.go("cancel1")
        return False

    result = apps.run(display, program, windowTimeout=90, settle=150, env=env, ready=close)
    check(seen == [True], "the output is read when the window goes (%s)" % stage)
    check(result.exitedAfterWindow and not result.crashed and result.returncode == 0,
          "the program ends as usual (%s)" % stage,
          "%s %s" % (result.returncode, (result.log or "")[-1500:]))
    said = [line for line in text(org.path("answers")).splitlines() if "importfile" in line]
    check(all("closed meanwhile" in line for line in said),
          "before the import was done (%s)" % stage, str(said))
    check(children(project) == before, "nothing half-made stays in the project (closed, %s)"
          % stage, str(children(project)))
    until(lambda: not readers(), 120)
    check(children(project) == before, "nor comes later (closed, %s)" % stage,
          str(children(project)))


def run(display, data, work):
    """Takes the place of organizer_stalls_test.run."""
    program = PROGRAM
    home = os.path.join(data, "users", "local")
    project = home
    if program == "organizer":
        project = os.path.join(home, "big")
        os.makedirs(project)
        shutil.copy(stalls.PROJECT_META, os.path.join(project, ".ecce-meta"))
    folder = os.path.join(work, "out")
    os.makedirs(folder)
    output = os.path.join(folder, NAME)
    with gzip.open(SCAN) as src:
        scan = src.read()
    with open(output, "wb") as dst:
        dst.write(scan * COPIES)
    for stage in ("first", "script"):
        closeWhileReading(display, project, output, work, stage)
    org = stalls.Organizer(work)
    open(org.path("commands"), "w").close()
    way = (OrganizerWay(org, project, output) if program == "organizer"
           else BuilderWay(org, output))
    ended = []

    def inspect(_display):
        # The pauses of the program's own start end with its first answer.
        if program == "organizer":
            way.answers()
        else:
            way.reached("go1")
        standing = time.monotonic()
        org.collect("start")
        before = children(project)
        folders = jobFolders()
        # As soon as the window shows; then while the code's script reads.
        for stage, there in (("first", None), ("script", scripts)):
            pressed = _display.appLog().count(PRESSED)
            began = time.monotonic()
            way.begin()
            if there:
                check(until(there, 60), "the import's script reads", str(readers()))
            check(way.cancel(), "the window of the import has a Cancel (%s)" % stage)
            busy = bool(readers())
            if there:
                check(bool(there()), "it was cancelled while that script ran", str(readers()))
            answer = way.end()
            if program == "builder":
                # Without a press the import ended before its window showed,
                # and every check below would blame the import for the test.
                log = _display.appLog()
                check(log.count(PRESSED) > pressed,
                      "Cancel was pressed before the import ended (%s)" % stage,
                      # Over 90 s at go1 and the script went on without the test.
                      "%.1f s, %.0f s after go1; %s" % (time.monotonic() - began,
                                                        began - standing, importLines(log)))
            check("cancel" in answer.lower(), "the import says so (%s)" % stage, answer)
            check(children(project) == before,
                  "nothing half-made stays in the project (%s)" % stage,
                  str(children(project)))
            if program == "builder":
                said = re.findall(r"BUILDER: import ended, \S*cancelled_scan ([a-z ]+),",
                                  _display.appLog())
                check(said[-1:] == ["not remembered"],
                      "the program does not remember it (%s)" % stage, str(said))
            if program == "organizer":
                check(way.answers() != "no answer", "the window answers (%s)" % stage)
            print("  the reading went on after Cancel: %s" % busy)
            if stage == "first":
                check(until(lambda: not readers(), 120), "the reading ends by itself",
                      str(readers()))
                check(until(lambda: jobFolders() == folders, 10),
                      "its folder is removed", str(jobFolders()))
                check(children(project) == before,
                      "the reading that ended later made nothing", str(children(project)))
        # The third begins while the second's reading goes on, with one scan
        # under the same name: storing all the copies would take minutes.
        with open(output + ".new", "wb") as dst:
            dst.write(scan)
        os.replace(output + ".new", output)
        way.begin()
        answer = way.end()
        made = [n for n in children(project) if n not in before]
        check(answer == "done" and len(made) == 1, "a file of the same name is imported afterwards",
              "%s %s" % (answer, made))
        # A number behind it would mean a cancelled one is still remembered.
        check(len(made) == 1 and re.fullmatch(r"cancelled_scan(\.out)?", made[0]),
              "under its own name", str(made))
        if made:
            meta = os.path.join(project, made[0], ".ecce-meta")
            check(until(lambda: re.search(r"ecce:state\t+Loaded", text(meta)), 300),
                  "its results are stored", "%s %s" % (children(project), text(meta)[-600:]))
        check(until(lambda: not readers(), 120), "no reading is left", str(readers()))
        check([n for n in children(project) if n not in before] == made,
              "and nothing else came", str(children(project)))
        org.collect("imports")
        check(org.worst("imports") <= LIMIT, "the window never stood still over %.1f s" % LIMIT,
              "%.2f s" % org.worst("imports"))
        if program == "builder":
            for i in range(5):
                open(org.path("leave%d.go" % i), "w").close()
            time.sleep(3)
        ended.append(True)

    env = {"ECCE_STALL_LOG": org.path("stalls"), "ECCE_FEEDBACK_STDERR": "1"}
    if program == "organizer":
        env.update({"ECCE_TEST_ORGANIZER": org.path("commands"),
                    "ECCE_TEST_ORGANIZER_ANSWERS": org.path("answers")})
    else:
        env["ECCE_BUILDER_SCRIPT"] = org.path("commands")
    result = apps.run(display, program, windowTimeout=90, settle=1, env=env, inspect=inspect)
    stalls.named(org.table)
    for action, seconds, where in org.table:
        if seconds:
            print("  %6.2f s  %s" % (seconds, action))
            for w in where[:3]:
                print("            " + w[:300])
    if os.environ.get("ECCE_IMPORT_CANCEL_LOG"):
        with open(os.environ["ECCE_IMPORT_CANCEL_LOG"], "w") as h:
            h.write(result.log or "")
    check(not result.crashed and ended, "the program ran to the end", (result.log or "")[-1500:])


if __name__ == "__main__":
    PROGRAM = sys.argv[1] if len(sys.argv) > 1 else "organizer"
    stalls.run, stalls.check = run, check
    sys.argv = sys.argv[:1]
    sys.exit(stalls.main())
