#!/usr/bin/env python3
"""
#1391: after a failed launch, the editor's Launch button launches again.

One process, the Launch panel of an ECCE-QM calculation set to a registered
machine whose ssh (tests/apps/fakessh/ssh) fails every connection.  The hook
`setup launch go` fails the launch; `setup launch button` then runs the
handler of the editor's own Launch button, which with the panel open must
press the panel's Launch, so a second round of ssh attempts follows.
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

DELAY = 1
failures = []


def check(ok, what, detail=""):
    print("%s %s%s" % ("ok   " if ok else "FAIL ", what,
                       ("\n      " + detail) if (detail and not ok) else ""))
    if not ok:
        failures.append(what)
    return ok


def run(display):
    data = tempfile.mkdtemp(prefix="ecce-launchbtn-data-")
    work = tempfile.mkdtemp(prefix="ecce-launchbtn-")
    try:
        project = os.path.join(data, "users", "local", "lbtn")
        os.makedirs(project)
        shutil.copy(pb.PROJECT_META, os.path.join(project, ".ecce-meta"))
        calc = os.path.join(project, "water-s")
        shutil.copytree(os.path.join(HERE, "..", "ecceqm", "fixtures",
                                     "h2o-geometry"), calc, symlinks=True)
        meta = open(os.path.join(calc, ".ecce-meta")).read()
        meta = re.sub(r"(ecce:state\t\t)\w+", r"\1ready", meta)
        meta = re.sub(r"(ecce:launch_machine\t\t)\S*", r"\1slowbox", meta)
        open(os.path.join(calc, ".ecce-meta"), "w").write(meta)
        url = "file://" + calc

        prefs = os.path.join(display.env()["ECCE_REALUSERHOME"], ".ECCE")
        os.makedirs(prefs, exist_ok=True)
        with open(os.path.join(prefs, "MyMachines"), "a") as h:
            h.write("slowbox\tslowbox.invalid\tLinux\tx86_64\tZen4\t4:1\tssh\t"
                    ":ECCE-QM\tMN:RD:SD:UN:PW\n")
        delay = os.path.join(work, "delay")
        with open(delay, "w") as h:
            h.write(str(DELAY))
        control = os.path.join(work, "cm")
        os.makedirs(control, mode=0o700)

        cmds = os.path.join(work, "commands")
        open(cmds, "w").close()

        def append(line, wait):
            with open(cmds, "a") as handle:
                handle.write(line + "\n")
            time.sleep(wait)

        failfile = os.path.join(work, "fail")
        attempts = os.path.join(work, "attempts")
        open(failfile, "w").close()
        open(attempts, "w").close()
        counts = []

        def count():
            counts.append(len(open(attempts).read().splitlines()))

        def inspect(_display):
            append("start CalculationEditor " + url, 30)
            append("setup launch", 6)
            append("setup launch go", 25)
            count()
            append("tabclick 0", 3)
            append("tabclick 1", 3)
            append("setup launch button", 25)
            count()
            append("tabs", 2)
            append("close", 3)
            append("answer", 3)
            append("answer no", 3)
            append("answer no", 20)

        op.setLayout(display, "normal")
        result = apps.run(display, "organizer", windowTimeout=60, settle=20,
                          env={"ECCE_ONE_PROCESS": "1",
                               "ECCE_TEST_ORGANIZER": cmds,
                               "ECCE_LOCAL_DATA": data,
                               "PATH": os.path.join(HERE, "fakessh") +
                               os.pathsep + display.env()["PATH"],
                               "FAKE_SSH_DELAY_FILE": delay,
                               "FAKE_SSH_FAIL_FILE": failfile,
                               "FAKE_SSH_ATTEMPTS": attempts,
                               "FAKE_SSH_LOG": os.path.join(work, "ssh.log"),
                               "ECCE_SSH_CONTROL_DIR": control,
                               "ECCE_ASKPASS": "/bin/false"},
                          inspect=inspect)
        log = result.log or ""
        lines = log.splitlines()

        def at(prefix):
            return [i for i, l in enumerate(lines)
                    if re.search(r"ECCE_TEST_ORGANIZER: %s[^:]*: " % prefix, l)]
        print("      ssh attempts after the panel's Launch, then after the "
              "editor's Launch button: %s" % counts)
        if not check(len(counts) == 2 and counts[0] > 0,
                     "the first launch failed through the fake ssh",
                     str(counts) + "\n" + log[-3000:]):
            return
        check(counts[1] > counts[0],
              "the editor's Launch button launched a second time",
              str(counts))
        check(not result.crashed and "Aborted" not in log,
              "no crash", result.signalName or log[-1500:])
    finally:
        shutil.rmtree(data, ignore_errors=True)
        shutil.rmtree(work, ignore_errors=True)


def main():
    def checkApp(display, name, results, verbose=False):
        run(display)
        if failures:
            results.fail("launch-button-after-failure", "; ".join(failures))
    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "organizer", "--budget", "900"] + \
        sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
