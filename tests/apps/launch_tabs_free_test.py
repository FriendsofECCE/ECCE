#!/usr/bin/env python3
"""
#1390: while a launch waits on a slow remote command, the other tabs work.

One process, the Launch panel of an ECCE-QM calculation set to a registered
machine whose ssh (tests/apps/fakessh/ssh) takes DELAY s per command.  The
hook `setup launch go` presses Launch; a hook answer came during the launch
if it was logged before that answer, or before a later `setup launch go`
that finds Launch still disabled.  `tabclick N`
presses the tab with mouse events, which a user's click shares and `tab N`
does not.  Checks: a click on the Organizer tab and one back switch tabs
during the launch; a second Launch and a close of the tab are refused
without a crash.  Exit 77 (skip) without an install or Xvfb.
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

DELAY = 2
failures = []


def check(ok, what, detail=""):
    print("%s %s%s" % ("ok   " if ok else "FAIL ", what,
                       ("\n      " + detail) if (detail and not ok) else ""))
    if not ok:
        failures.append(what)
    return ok


def run(display):
    data = tempfile.mkdtemp(prefix="ecce-launchfree-data-")
    work = tempfile.mkdtemp(prefix="ecce-launchfree-")
    control = ""
    try:
        project = os.path.join(data, "users", "local", "lfree")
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
        # A socket's path has about 100 characters: under a long TMPDIR ECCE
        # turned to libssh, past the fake ssh, and the launch ended at once.
        control = tempfile.mkdtemp(prefix="ecm", dir="/dev/shm" if os.path.isdir("/dev/shm") else None)

        cmds = os.path.join(work, "commands")
        open(cmds, "w").close()

        def append(line, wait):
            with open(cmds, "a") as handle:
                handle.write(line + "\n")
            time.sleep(wait)

        presses = []

        def inspect(_display):
            append("start CalculationEditor " + url, 30)
            append("setup launch", 6)
            append("tabs", 2)
            # The relabelled button must be drawn at its new width.
            append("setup launch get testwarning", 2)
            append("setup launch get launchdrawn", 1)
            # Runs the launch: the lines below are answered during it.
            append("setup launch go", 3)
            # A size warning takes a second press ("Launch anyway").
            if "label=Launch anyway" in (pb.answers(display.appLog(), "setup launch go") or [""])[-1]:
                append("setup launch go", 3)
            presses.append(len(pb.answers(display.appLog(), "setup launch go")) or 1)
            append("tabclick 0", 3)
            append("tabs", 1)
            append("tabclick 1", 3)
            append("setup launch go", 2)
            append("tabclose 1", 2)
            append("tabs", 1)
            time.sleep(60)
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
                               "FAKE_SSH_LOG": os.path.join(work, "ssh.log"),
                               "ECCE_SSH_CONTROL_DIR": control,
                               "ECCE_ASKPASS": "/bin/false"},
                          inspect=inspect)
        log = result.log or ""
        lines = log.splitlines()

        drawn = (pb.answers(log, "setup launch get launchdrawn") or [""])[-1]
        width = re.search(r"(\d+) of (\d+)", drawn)
        check(width and int(width.group(1)) >= int(width.group(2)),
              "after a warning the button is drawn as wide as Launch anyway needs",
              drawn)

        def at(prefix):
            return [i for i, l in enumerate(lines)
                    if re.search(r"ECCE_TEST_ORGANIZER: %s[^:]*: " % prefix, l)]
        go = at("setup launch go")[(presses or [1])[0] - 1:]
        click0, click1 = at("tabclick 0"), at("tabclick 1")
        print("      go answers at %s, tabclick 0 at %s, tabclick 1 at %s"
              % (go, click0, click1))
        a0, a1 = pb.answers(log, "tabclick 0"), pb.answers(log, "tabclick 1")
        try:
            sshlog = open(os.path.join(work, "ssh.log")).read()
        except OSError:
            sshlog = "(no ssh was run)"
        if not check(go and click0 and click1 and a0 and a1,
                     "all hook answers arrived",
                     "ssh commands:\n" + sshlog[-1500:] + "\n" + log[-3000:]):
            return
        #  The launch runs either inside the first go's answer, or after
        #  it returns while the button stays off: then the second go,
        #  sent after both clicks, finds Launch disabled.
        busyAfter = [i for i in go[1:]
                     if "launch=disabled" in lines[i]]
        if not busyAfter:
            print("      launch messages:\n" + "\n".join(l for l in lines if "ECCE_TEST_LAUNCH" in l))

        def during(i):
            return i < go[0] or any(i < j for j in busyAfter)
        check(during(click0[0]) and "selected=0" in a0[0],
              "a click on the Organizer tab during the launch switches to it",
              str((a0, click0, go, busyAfter)))
        check(during(click1[0]) and "selected=1" in a1[0],
              "a click on the editor tab during the launch switches back",
              str((a1, click1, go, busyAfter)))
        tabs = pb.answers(log, "tabs")
        check(len(tabs) >= 3 and "Editor" in tabs[2],
              "the editor tab is still open: its close was refused while the "
              "launch ran", str(tabs))
        check(not result.crashed and "Aborted" not in log,
              "no crash", result.signalName or log[-1500:])
    finally:
        shutil.rmtree(data, ignore_errors=True)
        shutil.rmtree(work, ignore_errors=True)
        shutil.rmtree(control, ignore_errors=True)


def main():
    def checkApp(display, name, results, verbose=False):
        run(display)
        if failures:
            results.fail("launch-tabs-free", "; ".join(failures))
    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "organizer", "--budget", "900"] + \
        sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
