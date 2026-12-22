#!/usr/bin/env python3
"""Connecting an SSH folder leaves the window answering (#1303).

A remembered SSH folder is reached through tests/apps/fakessh/ssh, which runs
each remote command here after DELAY seconds.  While a folder connects, the
"server roots" hook is asked again and again: every answer must come within
LIMIT, the root must say "(connecting...)", and it must be connected at the
end.  Five cases: a connect as the root's menu makes it, a connect at start,
a folder removed from the list while it connects or right after a cancelled connect,
and the window closed while one connects.  Exit 77 (skip) without an install or Xvfb.
"""
import getpass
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
import checks     # noqa: E402

DELAY = 5
LIMIT = 1.5      # hooks are read every 0.5 s

#  A run that records fewer checks skipped its body (#1309).
CHECKS = checks.Checks(20, "ssh connect async")
check = CHECKS


class Organizer(object):
    """The hook files of one Organizer run on fake ssh servers."""

    def __init__(self, display, servers):
        self.work = tempfile.mkdtemp(prefix="ecce-sshconn-")
        self.folder = os.path.join(self.work, "remote")
        for i in range(4):
            os.makedirs(os.path.join(self.folder, "d%02d" % i))
        os.makedirs(os.path.join(self.work, "cm"), mode=0o700)
        self.address = "sftp://%s@localhost:2299%s" % (getpass.getuser(), self.folder)
        self.display = display
        prefs = os.path.join(display.env()["ECCE_REALUSERHOME"], ".ECCE")
        os.makedirs(prefs, exist_ok=True)
        self.added = os.path.join(prefs, "AddedServers")
        self.saved = open(self.added).read() if os.path.exists(self.added) else None
        with open(self.added, "w") as h:
            h.write("ssh\tSlow\t%s\t%d\n" % (self.address, servers))
        for name, text in (("delay", str(DELAY)), ("commands", ""), ("ssh.log", "")):
            with open(self.path(name), "w") as h:
                h.write(text)
        self.seen = 0

    def path(self, name):
        return os.path.join(self.work, name)

    def command(self, line, timeout=120):
        with open(self.path("commands"), "a") as h:
            h.write(line + "\n")
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            rows = open(self.path("answers")).read().splitlines() \
                if os.path.exists(self.path("answers")) else []
            if len(rows) > self.seen:
                self.seen += 1
                return rows[self.seen - 1].split(": ", 1)[-1]
            time.sleep(0.03)
        return "no answer"

    def watch(self, until, timeout=90):
        """Ask for the roots until until(answer); (longest wait, answers)."""
        worst, answers, end = 0.0, [], time.monotonic() + timeout
        while time.monotonic() < end:
            t0 = time.monotonic()
            answers.append(self.command("server roots"))
            worst = max(worst, time.monotonic() - t0)
            if until(answers[-1]):
                break
            time.sleep(0.1)
        return worst, answers

    def sshCommands(self):
        return len(open(self.path("ssh.log")).read().splitlines())

    def run(self, inspect):
        env = {"ECCE_TEST_ORGANIZER": self.path("commands"),
               "ECCE_TEST_ORGANIZER_ANSWERS": self.path("answers"),
               "PATH": os.path.join(HERE, "fakessh") + os.pathsep + self.display.env()["PATH"],
               "FAKE_SSH_DELAY_FILE": self.path("delay"), "FAKE_SSH_LOG": self.path("ssh.log"),
               "ECCE_SSH_CONTROL_DIR": self.path("cm"), "ECCE_ASKPASS": "/bin/false",
               "ECCE_LOCAL_DATA": self.path("local"), "ECCE_FEEDBACK_STDERR": "1",
               "ECCE_SSH_TIMING": "1"}
        # A new window can get the number of one that is just going away, and
        # apps.run() would not see it.
        end = time.monotonic() + 15
        while time.monotonic() < end and any("Organizer" in t for _, t in self.display.windows()):
            time.sleep(0.3)
        try:
            return apps.run(self.display, "organizer", windowTimeout=60, settle=1,
                            env=env, inspect=lambda _display: inspect(self))
        finally:
            if self.saved is None:
                if os.path.exists(self.added):
                    os.remove(self.added)
            else:
                with open(self.added, "w") as h:
                    h.write(self.saved)
            shutil.rmtree(self.work, ignore_errors=True)


def connected(roots):
    return "Slow (SSH)" in roots and "connect" not in roots


def guiScripts(log):
    """Remote scripts run on the GUI thread, which makes the tree root."""
    steps = re.findall(r"ecce-ssh-timing +\d+ ms \[(\d+)\] (.*)", log)
    gui = set(tid for tid, step in steps if "tree root made" in step)
    if len(gui) != 1 or not any("runRemote" in step for _, step in steps):
        return ["no timing lines to judge by"]
    return [step for tid, step in steps if tid in gui and "runRemote" in step]


def judge(case, result, worst, answers):
    check(not result.crashed and answers, case + ": the Organizer ran",
          (result.log or "")[-1500:])
    check(worst < LIMIT, "%s: every hook is answered within %.1f s while each remote "
          "command takes %d s" % (case, LIMIT, DELAY), "%.2f s" % worst)
    if case != "removed":       # there no root is made
        check(not guiScripts(result.log or ""), case + ": no remote script runs on the GUI thread",
              "\n".join(guiScripts(result.log or "")[:6]))
    said = [l for l in (result.log or "").splitlines() if "onnected to" in l or "ssh" in l.lower()]
    check(any("(connecting...)" in a for a in answers), case + ": the root says it is connecting",
          "%s\n%s" % (answers[:3], "\n".join(said[-8:])))


def run(display):
    out = {}

    def fromMenu(org):
        org.command("server roots")
        out["queued"] = org.command("server connectlater Slow")
        out["menu"] = org.watch(connected)
        out["scripts"] = org.sshCommands()
        with open(org.path("delay"), "w") as h:
            h.write("0")
        # The root is a usable one: its folder can be selected and listed.
        org.command("select %s/" % org.address)
        end = time.monotonic() + 30
        while time.monotonic() < end and not org.command("listing").startswith("idle"):
            time.sleep(0.2)
        out["kids"] = org.command("treechildren %s/" % org.address)

    result = Organizer(display, 0).run(fromMenu)
    worst, answers = out.get("menu", (99, []))
    judge("menu", result, worst, answers)
    check(bool(answers) and connected(answers[-1]), "menu: the folder connects", str(answers[-1:]))
    check(all("d%02d" % i in out.get("kids", "") for i in range(4)),
          "menu: the connected folder lists", out.get("kids", ""))

    def atStart(org):
        org.command("server roots")     # the program's own start is not timed
        out["start"] = org.watch(connected)

    result = Organizer(display, 1).run(atStart)
    worst, answers = out.get("start", (99, []))
    judge("start", result, worst, answers)
    check(bool(answers) and connected(answers[-1]), "start: the folder connects", str(answers[-1:]))

    def removed(org):
        org.command("server roots")
        first = org.watch(lambda a: "(connecting...)" in a)
        t0 = time.monotonic()
        out["removehook"] = org.command("server remove Slow")
        gone = org.watch(lambda a: "Slow" not in a, 30)
        out["goneafter"] = time.monotonic() - t0
        # past the worker's end: its result must not bring the root back
        time.sleep(4 * DELAY)
        out["later"] = org.command("server roots")
        out["removed"] = (max(first[0], gone[0]), first[1] + gone[1])

    result = Organizer(display, 1).run(removed)
    worst, answers = out.get("removed", (99, []))
    judge("removed", result, worst, answers)
    check(out.get("goneafter", 99) < 3 and "Slow" not in out.get("later", "Slow"),
          "removed: the root goes at once and stays away",
          "%.1f s, later %s" % (out.get("goneafter", 99), out.get("later")))

    def cancelled(org):
        org.command("server roots")
        org.command("server connectlater Slow")
        time.sleep(2.5)                 # the dialog comes after 1 s
        out["pressed"] = org.command("server connectcancel")
        off = org.watch(lambda a: "not connected" in a, 20)
        t0 = time.monotonic()
        org.command("server remove Slow")
        gone = org.watch(lambda a: "Slow" not in a, 30)
        out["cancelgone"] = time.monotonic() - t0
        time.sleep(4 * DELAY)
        out["cancellater"] = org.command("server roots")
        out["cancelled"] = (max(off[0], gone[0]), off[1] + gone[1])

    result = Organizer(display, 0).run(cancelled)
    worst, answers = out.get("cancelled", (99, []))
    check(not result.crashed and answers, "cancelled: the Organizer ran", (result.log or "")[-1500:])
    check(out.get("pressed") == "pressed", "cancelled: Cancel is pressed in the connect dialog",
          str(out.get("pressed")))
    check(worst < LIMIT and out.get("cancelgone", 99) < 3,
          "cancelled: removing the folder right after does not wait for the worker",
          "%.1f s, slowest answer %.1f s" % (out.get("cancelgone", 99), worst))
    check("Slow" not in out.get("cancellater", "Slow"), "cancelled: the root stays away",
          str(out.get("cancellater")))

    def closed(org):
        org.watch(lambda a: "(connecting...)" in a)
        org.command("close", 5)
        time.sleep(2)
        org.command("answer yes", 3)      # if it asks before quitting
        time.sleep(3 * DELAY)
        out["gone"] = org.command("server roots", 3) == "no answer"

    result = Organizer(display, 1).run(closed)
    check(out.get("gone") and not result.crashed and "Segmentation" not in (result.log or "")
          and "terminate called" not in (result.log or ""),
          "closed: the window closes while a folder connects, without a crash",
          "gone=%s rc=%s\n%s" % (out.get("gone"), result.returncode, (result.log or "")[-1500:]))
    print("  answers took at most %.2f s (menu), %.2f s (start), %.2f s (removed); %d remote commands"
          % (out["menu"][0], out["start"][0], out["removed"][0], out["scripts"]))


def main():
    def check_app(display, name, results, verbose=False):
        run(display)
        CHECKS.recordOn(results)
    run_tests.checkApp = check_app
    sys.argv = [sys.argv[0], "--app", "organizer"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
