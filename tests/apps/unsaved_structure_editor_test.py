#!/usr/bin/env python3
"""The Editor opened beside a structure not saved yet, headless.

A new calculation is opened in the Builder, a molecule is made and not saved,
and the Calculation Editor opens in a second tab.  The Editor must show the
code, and saving the structure must reach the Editor and leave ECCE running.

`--order` runs other steps, `--code` other codes (with commas), to find out
what is affected.  Steps, in any order, `all` for the orders in ORDERS:
  builder  the Builder opens          draw     a water molecule, not saved
  summary  its Calculation Summary    save     File > Save in the Builder
  editor   the Editor opens           code     another code's button
  close    the Editor's tab closes
  sibling  the Builder of another calculation in the folder lists the
           structures it can take coordinates from
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps       # noqa: E402
import isolate    # noqa: E402
import xdisplay   # noqa: E402

SKIP = 77
#  "sibling" reads the structure that is not stored yet, and the message of
#  that stays on the calculation every tab shares.
REPORTED = "builder,draw,sibling,editor,save"
ORDERS = (REPORTED, "builder,draw,editor,save",
          "builder,summary,draw,editor,save",
          "editor,close,builder,draw,editor,save",
          "editor,builder,draw,save", "editor,code,builder,draw,save",
          "builder,draw,save,editor")
SCRIPT = {"builder": "", "draw": "smiles O\nsavestate\n",
          "summary": "panel Calculation Summary\nwait 1500\n",
          "save": "savemenu\nwait 500\nsavestate\n"}
failures = []


def check(ok, what, detail=""):
    print("  %s %s" % ("ok  " if ok else "FAIL", what), flush=True)
    if not ok:
        failures.append(what)
        for line in str(detail).splitlines()[-12:]:
            print("      | " + line[-250:])
    return ok


class Session(object):
    """The three command files of one ECCE and what it has answered."""

    def __init__(self, work, order):
        self.work = work
        self.organizer = os.path.join(work, "organizer.commands")
        self.editor = os.path.join(work, "editor.commands")
        self.builder = os.path.join(work, "builder.script")
        for path in (self.organizer, self.editor):
            open(path, "w").close()
        with open(self.builder, "w") as f:
            for i, step in enumerate(w for w in order if w in SCRIPT):
                f.write("%sshot %d\n" % (SCRIPT[step], i))
        self.shots = 0

    def log(self):
        return apps.log_so_far()

    def wait(self, pattern, seconds):
        end = time.time() + seconds
        while time.time() < end:
            m = re.search(pattern, self.log(), re.M)
            if m:
                return m
            time.sleep(0.3)
        return None

    def send(self, path, line):
        with open(path, "a") as f:
            f.write(line + "\n")

    def ask(self, path, name, line, seconds=20):
        """The answer to one more `line`; None when ECCE does not answer."""
        pattern = r"^%s: %s: (.*)$" % (name, re.escape(line))
        before = len(re.findall(pattern, self.log(), re.M))
        self.send(path, line)
        end = time.time() + seconds
        while time.time() < end:
            found = re.findall(pattern, self.log(), re.M)
            if len(found) > before:
                return found[-1]
            time.sleep(0.3)
        return None

    def askOrganizer(self, line, seconds=20):
        return self.ask(self.organizer, "ECCE_TEST_ORGANIZER", line, seconds)

    def askEditor(self, line, seconds=20):
        return self.ask(self.editor, "ECCE_TEST_CALCED", line, seconds)

    def buildStep(self, seconds=40):
        """Let the Builder's script do its next step; whether it is done."""
        if self.shots:
            open(os.path.join(self.work, "%d.go" % (self.shots - 1)), "w").close()
        path = os.path.join(self.work, "%d.ready" % self.shots)
        self.shots += 1
        end = time.time() + seconds
        while time.time() < end and not os.path.exists(path):
            time.sleep(0.2)
        return os.path.exists(path)


def steps(s, code, order):
    """Click through one order; the facts seen on the way."""
    seen = {}
    if s.askOrganizer("newproject unsaved", 60) is None:
        return seen
    made = s.askOrganizer("newcalc unsaved water " + code, 30) or ""
    if not made.startswith("ok "):
        seen["made"] = made
        return seen
    url = made[3:].strip()
    other = ""
    if "sibling" in order:
        made = s.askOrganizer("newcalc unsaved other " + code, 30) or ""
        other = made[3:].strip()

    for step in order:
        if step == "editor":
            s.send(s.organizer, "start CalculationEditor " + url)
            seen["bar"] = s.askEditor("codebar", 40)
            seen["state"] = s.askEditor("state")
            time.sleep(2)       # what follows the first drawing of the panel
        elif step == "close":
            s.askOrganizer("tabclose 1")
            time.sleep(3)
        elif step == "sibling":
            # A Builder reads its script when it opens.
            with open(s.builder, "w") as f:
                f.write("smiles O\nmenu Edit|Take Coordinates From...\n")
            s.send(s.organizer, "start Builder " + other)
            s.wait(r"^BUILDER: smiles(.|\n)*^BUILDER: smiles", 40)
            time.sleep(3)
            # The box that says no other calculation has such a structure.
            seen["sibling"] = s.askOrganizer("answer")
            time.sleep(1)
        elif step == "code":
            seen["code"] = s.askEditor("setup code ORCA")
            time.sleep(2)
            seen["bar"] = s.askEditor("codebar")
        else:
            if step == "builder":
                s.send(s.organizer, "start Builder " + url)
            seen[step] = s.buildStep()
            # A save's notice, and the Editor's answer to it.
            time.sleep(4 if step == "save" else 1)
    seen["alive"] = s.askOrganizer("inprocess", 10)
    if seen["alive"] is not None:
        seen["after"] = s.askEditor("state")
        seen["thumb"] = s.askEditor("thumbinfo")
        seen["tabs"] = s.askOrganizer("tabs")
    folder = re.sub(r"^file://", "", url)
    seen["stored"] = any(n.startswith("chemsys")
                         for _d, _s, files in os.walk(folder) for n in files)
    return seen


def runOne(display, code, order, shot):
    label = "%s, %s" % (code, order)
    print("== " + label, flush=True)
    work = tempfile.mkdtemp(prefix="unsaved-",
                            dir=os.environ.get("ECCE_REALUSERHOME"))
    s = Session(work, order.split(","))

    def drive(_display):
        seen = steps(s, code, order.split(","))
        if shot and seen.get("alive") is not None:
            s.askOrganizer("snap " + shot)
        return seen

    try:
        result = apps.run(display, "organizer", windowTimeout=60, settle=6,
                          env={"ECCE_ONE_PROCESS": "1",
                               "ECCE_LOCAL_DATA": os.path.join(work, "data"),
                               "ECCE_TEST_ORGANIZER": s.organizer,
                               "ECCE_TEST_CALCED": s.editor,
                               "ECCE_BUILDER_SCRIPT": s.builder,
                               "ECCE_BUILDER_SCRIPT_EACH": "1"},
                          inspect=drive)
    finally:
        shutil.rmtree(work, ignore_errors=True)
    seen = result.inspected or {}
    log = result.log or ""
    for key in sorted(seen):
        print("     %s: %s" % (key, str(seen[key])[:200]))
    if not check(seen.get("builder") and seen.get("draw") and
                 re.search(r"^BUILDER: dirty=1 ", log, re.M),
                 "%s: a molecule is drawn and not saved" % label, log[-2000:]):
        return
    check("code=" in str(seen.get("bar")),
          "%s: the Editor shows its code bar" % label, seen.get("bar"))
    theory = r"theory=[^/ ]+/"
    if order.endswith("save,editor"):
        check(re.search(theory, str(seen.get("state"))),
              "%s: the Editor opens with a theory" % label, seen.get("state"))
    if not check(seen.get("alive") is not None and
                 result.returncode not in (-6, -11),
                 "%s: ECCE still runs after the save" % label,
                 "returncode %s\n%s" % (result.returncode, log[-1500:])):
        return
    check(seen.get("stored"), "%s: the structure is stored" % label)
    check(re.search(theory, str(seen.get("after"))),
          "%s: the Editor has a theory after the save" % label,
          seen.get("after"))
    check(re.search(r"atoms=3\b", str(seen.get("thumb"))),
          "%s: the Editor shows the molecule after the save" % label,
          seen.get("thumb"))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--code", default="ECCE-QM")
    parser.add_argument("--order", default=REPORTED)
    parser.add_argument("--snap", default="", help="picture of the end, a PNG")
    args = parser.parse_args()
    if not os.path.exists(os.path.join(apps.WRAPPERS, "ecce-organizer")):
        print("SKIP: no ecce-organizer under %s" % apps.WRAPPERS)
        return SKIP
    if not shutil.which("Xvfb"):
        print("SKIP: no Xvfb")
        return SKIP
    try:
        settings = isolate.apply(apps.INSTALL)
    except isolate.IsolationError as exc:
        print("refusing to run: %s" % exc)
        return 1
    print(isolate.describe(settings), flush=True)
    os.environ["ECCE_NO_REAP"] = "1"
    os.environ.pop("DISPLAY", None)
    services = os.path.join(apps.INSTALL, "bin", "ecce-gateway-")
    with xdisplay.Display() as display:
        subprocess.run([services + "start"], env=display.env(), timeout=180)
        try:
            for code in args.code.split(","):
                for order in ORDERS if args.order == "all" else args.order.split("+"):
                    runOne(display, code, order, args.snap)
        finally:
            # ECCE_NO_REAP would keep ecce-gateway-stop from stopping the broker.
            env = dict(display.env())
            env.pop("ECCE_NO_REAP", None)
            subprocess.run([services + "stop"], env=env, timeout=120)
    print("FAILED: " + ", ".join(failures) if failures else "PASSED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
