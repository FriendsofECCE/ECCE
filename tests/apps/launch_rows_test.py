#!/usr/bin/env python3
"""
The rows of the Launch panel are drawn where they are laid out.

Another machine in a scrolled Launch panel shows and hides whole blocks of
rows while the panel's own size may stay.  GTK then kept rows at their old
places: they overlapped, and clicks missed the machine list.  Switches from
a machine reached directly to one with queues and back, scrolled both times,
and asks which widgets are drawn elsewhere than laid out, whether the panel
still scrolls, and whether it still takes a machine.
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
import run_tests  # noqa: E402
import progress_box_test as pb  # noqa: E402
import one_process_test as op   # noqa: E402

failures = []


def check(ok, what, detail=""):
    print("%s %s%s" % ("ok   " if ok else "FAIL ", what,
                       ("\n      " + detail) if (detail and not ok) else ""))
    if not ok:
        failures.append(what)
    return ok


def run(display):
    data = tempfile.mkdtemp(prefix="ecce-launchrows-data-")
    work = tempfile.mkdtemp(prefix="ecce-launchrows-")
    try:
        project = os.path.join(data, "users", "local", "lrows")
        os.makedirs(project)
        shutil.copy(pb.PROJECT_META, os.path.join(project, ".ecce-meta"))
        calc = os.path.join(project, "water-s")
        shutil.copytree(os.path.join(HERE, "..", "ecceqm", "fixtures",
                                     "h2o-geometry"), calc, symlinks=True)
        meta = open(os.path.join(calc, ".ecce-meta")).read()
        meta = re.sub(r"(ecce:state\t\t)\w+", r"\1ready", meta)
        meta = re.sub(r"(ecce:launch_machine\t\t)\S*", r"\1plainbox", meta)
        open(os.path.join(calc, ".ecce-meta"), "w").write(meta)
        url = "file://" + calc

        prefs = os.path.join(display.env()["ECCE_REALUSERHOME"], ".ECCE")
        os.makedirs(prefs, exist_ok=True)
        with open(os.path.join(prefs, "MyMachines"), "a") as h:
            h.write("plainbox\tplainbox.invalid\tLinux\tx86_64\tZen4\t4:1\tssh\t"
                    ":ECCE-QM\tMN:RD:SD:UN:PW\n")
            h.write("queuebox\tqueuebox.invalid\tLinux\tx86_64\tZen4\t256:32\tssh\t"
                    ":ECCE-QM\tMN:RD:SD:UN:Q:AA:TL:MM:SS\n")
        with open(os.path.join(prefs, "Queues"), "a") as h:
            h.write("Queues: queuebox\nqueuebox|queueMgrName:   Slurm\n"
                    "queuebox|prefFile:       queuebox.Q\n")
        with open(os.path.join(prefs, "queuebox.Q"), "w") as h:
            h.write("Queues: normal\nnormal|minProcessors: 1\n"
                    "normal|maxProcessors: 256\nnormal|runLimit: 1440\n")

        cmds = os.path.join(work, "commands")
        open(cmds, "w").close()

        def ask(line, wait=2):
            with open(cmds, "a") as handle:
                handle.write(line + "\n")
            time.sleep(wait)

        def inspect(_display):
            ask("start CalculationEditor " + url, 30)
            ask("setup launch", 6)
            for box in ("queuebox", "plainbox", "queuebox"):
                ask("setup launch get scroll 8")
                ask("setup launch get pick " + box, 4)
                ask("setup launch get machine")
                ask("setup launch get misdrawn")
                ask("setup launch get scroll 0")
                ask("setup launch get scroll 5")
                ask("setup launch get misdrawn")
            ask("close", 3)
            ask("answer no", 10)

        op.setLayout(display, "normal")
        result = apps.run(display, "organizer", windowTimeout=60, settle=20,
                          env={"ECCE_ONE_PROCESS": "1",
                               "ECCE_TEST_ORGANIZER": cmds,
                               "ECCE_LOCAL_DATA": data,
                               "ECCE_ASKPASS": "/bin/false"},
                          inspect=inspect)
        log = result.log or ""
        picks = [a for b in ("queuebox", "plainbox")
                 for a in pb.answers(log, "setup launch get pick " + b)]
        check(len(picks) == 3 and all(p.strip() == "ok" for p in picks),
              "each machine was picked", str(picks) + "\n" + log[-2000:])
        names = [a.strip() for a in pb.answers(log, "setup launch get machine")]
        check(names == ["queuebox", "plainbox", "queuebox"],
              "the panel takes each machine in turn", str(names))
        drawn = pb.answers(log, "setup launch get misdrawn")
        check(len(drawn) == 6 and all(d.strip() == "[]" for d in drawn),
              "every row is drawn where it is laid out", "\n      ".join(drawn))
        moved = pb.answers(log, "setup launch get scroll 5")
        for a in moved:
            m = re.search(r"at=(\d+) height=(\d+) view=(\d+)", a)
            check(m and (int(m.group(1)) > 0 or
                         int(m.group(2)) < int(m.group(3)) + 10),
                  "a panel taller than its area scrolls", a)
        check(len(moved) == 3, "the panel answered every scroll", str(moved))
        check(not result.crashed and "Aborted" not in log,
              "no crash", result.signalName or log[-1500:])
    finally:
        shutil.rmtree(data, ignore_errors=True)
        shutil.rmtree(work, ignore_errors=True)


def main():
    def checkApp(display, name, results, verbose=False):
        run(display)
        if failures:
            results.fail("launch-rows", "; ".join(failures))
    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "organizer", "--budget", "600"] + \
        sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
