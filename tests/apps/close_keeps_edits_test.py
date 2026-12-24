#!/usr/bin/env python3
"""
Closing the main window as a desktop does it, close box and Alt+F4 under a
window manager, asks Quit ECCE whatever tab is in front and never drops an
edit (#1291), headless.

The edit is lost if a tool closes although its Save did not happen: Save As
dismissed in the Builder, Cancel at the Calculation Editor's question about
an input file edited by hand.  The tool then has to stay, and the Quit with it.
"""

import os
import re
import shutil
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps          # noqa: E402
import run_tests     # noqa: E402
import progress_box_test as pb          # noqa: E402
import one_process_test as one          # noqa: E402

try:
    import small_wm  # noqa: E402
except ImportError:
    print("SKIP: python3-xlib is not installed")
    sys.exit(77)

failures = []
MAIN = "ECCE Organizer"          # the start of the main window's title


def check(ok, what, detail=""):
    print(("ok   " if ok else "FAIL ") + what)
    if detail and not ok:
        print("     " + str(detail).replace("\n", "\n     ")[-1500:])
    if not ok:
        failures.append(what)
    sys.stdout.flush()


class Session(object):
    """The Organizer under small_wm; `steps(self)` is what the user does."""

    def __init__(self, display, layout, steps, env=None):
        one.setLayout(display, layout)
        self.name = ":%s" % display.number
        self.display = display
        self.work = tempfile.mkdtemp(prefix="ecce-closekeeps-")
        try:
            project = os.path.join(self.work, "users", "local", "closekeeps")
            os.makedirs(project)
            shutil.copy(pb.PROJECT_META, os.path.join(project, ".ecce-meta"))
            self.calc = "file://" + pb.makeCalc(project, "water-k", "created",
                                                None)
            self.cmds = os.path.join(self.work, "commands")
            open(self.cmds, "w").close()
            wm = subprocess.Popen([sys.executable,
                                   os.path.join(HERE, "small_wm.py")],
                                  env=dict(os.environ, DISPLAY=self.name),
                                  stdout=subprocess.DEVNULL)
            try:
                self.result = apps.run(
                    display, "organizer", windowTimeout=60, settle=20,
                    env=dict({"ECCE_ONE_PROCESS": "1",
                              "ECCE_TEST_ORGANIZER": self.cmds,
                              "ECCE_LOCAL_DATA": self.work}, **(env or {})),
                    inspect=lambda _display: steps(self))
            finally:
                wm.terminate()
                wm.wait()
        finally:
            shutil.rmtree(self.work, ignore_errors=True)

    def do(self, line, wait=3):
        """One hook command; what it answered."""
        before = len(self.display.appLog())
        with open(self.cmds, "a") as handle:
            handle.write(line + "\n")
        time.sleep(wait)
        got = pb.answers(self.display.appLog()[before:], line.split()[0])
        return got[-1] if got else ""

    def closeBox(self, title=MAIN):
        found = small_wm.clickClose(self.name, title)
        time.sleep(4)
        return found

    def altF4(self):
        small_wm.altF4(self.name)
        time.sleep(4)

    def quit(self):
        """The main window's close box, and Quit in the question."""
        self.closeBox()
        small_wm.clickLastButton(self.name, "Quit ECCE")
        time.sleep(4)

    def yes(self):
        small_wm.clickLastButton(self.name, "Changes?")
        time.sleep(4)


def asksWithEveryTab(display):
    def steps(s):
        for tool, args in ((None, ""), ("Builder", s.calc),
                           ("CalculationEditor", s.calc),
                           ("Launcher", s.calc),
                           ("CalculationViewer", s.calc)):
            if tool:
                s.do("start %s %s" % (tool, args), 20)
            name = tool or "Organizer"
            tab = re.search(r"\d+:([^:*]*)\*", s.do("tabs"))
            print("     in front: %s" % (tab.group(1) if tab else "?"))
            for how, act in (("close box", s.closeBox), ("Alt+F4", s.altF4)):
                act()
                got = s.do("answer cancel")
                check(got == "answered Quit ECCE",
                      "%s tab, %s: asks Quit ECCE" % (name, how), got)
            s.do("menu exit")
            got = s.do("answer cancel")
            check(got == "answered Quit ECCE",
                  "%s tab, File > Quit: asks Quit ECCE" % name, got)
        # The question's own close box is its Cancel.
        s.closeBox()
        s.closeBox("Quit ECCE")
        check("Builder=" in s.do("inprocess"),
              "closing the question itself keeps the session")
    Session(display, "small", steps)


def builderKeepsEdit(display):
    script = tempfile.NamedTemporaryFile("w", suffix=".script", delete=False)
    script.write("wait 3000\nadd C Tetrahedral 8 0 0\nsavestate\n")
    script.close()

    def steps(s):
        s.do("start Builder", 25)       # no calculation: Save is Save As
        check("BUILDER: dirty=1" in s.display.appLog(), "Builder: edited",
              s.display.appLog()[-800:])
        s.quit()
        got = s.do("answer cancel")
        check(got == "answered Save Builder Changes?",
              "Builder: Quit asks about the edit", got)
        check("Builder=1" in s.do("inprocess"),
              "Builder: Cancel there keeps the Builder")
        s.quit()
        s.yes()
        got = s.do("answer cancel")
        check(got.startswith("answered") and "Quit" not in got and
              "Changes" not in got, "Builder: Yes opens Save As", got)
        check("Builder=1" in s.do("inprocess"),
              "Builder: Cancel in Save As keeps the Builder and the edit")
        s.quit()
        s.do("answer no", 20)
    try:
        r = Session(display, "small", steps,
                    {"ECCE_BUILDER_SCRIPT": script.name}).result
        check(r.returncode == 0 and "Aborted" not in r.log,
              "Builder: No ends the session cleanly",
              "returncode %s\n%s" % (r.returncode, r.log[-800:]))
    finally:
        os.unlink(script.name)


def editorKeepsEdit(display):
    def steps(s):
        # Any fingerprint but the file's own: edited after ECCE wrote it.
        folder = s.calc[len("file://"):]
        with open(os.path.join(folder, ".ecce-meta"), "a") as handle:
            handle.write(".\t%sinputfingerprint\t\tother\n" % pb.NS)
        s.do("start CalculationEditor " + s.calc, 25)
        s.do("setup theory", 6)
        s.do("setup set ES.Theory.SCF.ConvergenceIterations 37", 6)
        s.quit()
        got = s.do("answer cancel")
        check(got == "answered Save NWChem Editor Changes?",
              "Editor: Quit asks about the edit", got)
        check("CalculationEditor=1" in s.do("inprocess"),
              "Editor: Cancel there keeps the editor")
        s.quit()
        s.yes()
        got = s.do("answer cancel")
        check("input file" in got, "Editor: Yes asks about the edited input "
              "file", got)
        check("CalculationEditor=1" in s.do("inprocess"),
              "Editor: Cancel there keeps the editor and the edit")
        s.quit()
        s.do("answer no", 20)
    r = Session(display, "normal", steps).result
    check(r.returncode == 0 and "Aborted" not in r.log,
          "Editor: No ends the session cleanly",
          "returncode %s\n%s" % (r.returncode, r.log[-800:]))


def main():
    def checkApp(display, name, results, verbose=False):
        only = os.environ.get("ECCE_CLOSE_ONLY", "")
        for case in (builderKeepsEdit, editorKeepsEdit, asksWithEveryTab):
            if only in case.__name__:
                case(display)
        if failures:
            results.fail("close-keeps-edits", "; ".join(failures))
    run_tests.checkApp = checkApp
    sys.argv = [sys.argv[0], "--app", "organizer", "--budget", "1700"] + sys.argv[1:]
    return run_tests.main()


if __name__ == "__main__":
    sys.exit(main())
