#!/usr/bin/env python3
"""Every program and every tool of the Organizer opens its window (first test).

  smoke_windows_test.py [NAME ...]     only the parts whose name holds NAME

A fault in a constructor ends a program at its start, and the GUI tests then
fail one by one, hours later, as if they had nothing in common.  This starts
  - each installed program with a window, once, on its own;
  - the Calculation Editor on one stored calculation per code, and that code's
    Theory Details from it;
  - the Organizer as one program, and in it each tool and each window of the
    Tools menu,
and fails with the name, the exit status or signal and the last 15 lines of
output.  It looks no further: what a window does is the other tests' business.
No data server; a broker only for the Organizer, whose tools report through it
that they are up.  Private Xvfb displays.  Exit 77 without an
install of this tree or without Xvfb.  ECCE_SMOKE_LOG=<log of a run just made>
repeats that result instead (tools/offload runs this test before the others).
"""

import concurrent.futures
import os
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import apps                              # noqa: E402
import cases                             # noqa: E402
import isolate                           # noqa: E402
import monolith_campaign_test as campaign  # noqa: E402
import run_tests                         # noqa: E402
import xdisplay                          # noqa: E402

WINDOW = 60       # seconds a window may take, on a loaded machine too
SETTLE = 1.5      # a window that is up must also survive its first layout
FAULTS = (("SIGSEGV", r"SIGSEGV|Segmentation fault"),
          ("SIGABRT", r"SIGABRT|\bAborted\b"),
          ("framework not set", r"framework not set"),
          ("Unhandled exception", r"[Uu]nhandled exception"),
          ("terminating", r"\bterminating\b|terminate called"))
MARK = "windows do not open: "

_say = threading.Lock()
failed = []


def verdict(name, started, problem=None, log="", status=None):
    """Print one part's result; `problem` None and no fault in the log is ok."""
    faults = [n for n, rx in FAULTS if re.search(rx, log)]
    if status is not None and status > 128 or (status or 0) < 0:
        try:
            faults.append(signal.Signals(
                -status if status < 0 else status - 128).name)
        except ValueError:
            pass
    faults = list(dict.fromkeys(faults))
    with _say:
        if not problem and not faults:
            print("ok    %-34s %5.1f s" % (name, time.time() - started), flush=True)
            return True
        failed.append(name)
        print("FAIL  %s: %s%s%s" % (
            name, problem or "its window opened, but its output names a fault",
            "" if status is None else ", exit status %s" % status,
            " [%s]" % ", ".join(faults) if faults else ""))
        lines = [l for l in log.splitlines() if l.strip() and
                 not re.match(r"ECCE_TEST_ORGANIZER: (toolstate|dialoginfo):", l)][-15:]
        print("\n".join("      | " + l[:300] for l in lines) or
              "      | (no output)", flush=True)
        return False


def shown(display):
    """Ids of the windows on screen, without the toolkit's 10x10 helpers."""
    def info(*args):
        try:
            return subprocess.run(["xwininfo", "-display", display.name] + list(args),
                                  stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                                  timeout=20).stdout.decode("utf-8", "replace")
        except subprocess.TimeoutExpired:
            return ""
    big = [m.group(1) for m in re.finditer(
        r"^ {5}(0x[0-9a-f]+) .*?\s(\d+)x(\d+)\+", info("-root", "-children"), re.M)
        if int(m.group(2)) > 100 and int(m.group(3)) > 50]
    return {w for w in big if "IsViewable" in info("-id", w)}


class Program(object):
    """One program on a display of its own, from start to stop."""

    def __init__(self, display, name, args=(), env=None):
        self.display, self.name = display, name
        self.log = tempfile.TemporaryFile()
        self.started = time.time()
        self.proc = subprocess.Popen(
            [os.path.join(apps.WRAPPERS, "ecce-" + name)] + list(args),
            env=dict(display.env(), ECCE_NO_MESSAGING="1", **(env or {})), stdout=self.log,
            stderr=subprocess.STDOUT, start_new_session=True)

    def text(self):
        self.log.seek(0)
        return self.log.read().decode("utf-8", "replace")

    def waitWindow(self, before=frozenset()):
        """None once a window not in `before` is up and stays, else why not."""
        deadline = time.time() + WINDOW
        while time.time() < deadline:
            if self.proc.poll() is not None:
                return "it ended before its window opened"
            if shown(self.display) - before:
                time.sleep(SETTLE)
                if self.proc.poll() is not None:
                    return "it ended after its window opened"
                return None
            time.sleep(0.3)
        return "no window within %d s" % WINDOW

    def stop(self):
        apps._terminate(self.proc)
        for _ in range(20):               # the next program's window is not this one's
            if not shown(self.display):
                break
            time.sleep(0.2)


def program(display, name, args=()):
    p = Program(display, name, args)
    problem = p.waitWindow()
    status = p.proc.poll()
    log = p.text()
    p.stop()
    verdict(name, p.started, problem, log, status)


def details(display, code, url):
    """The editor on one stored calculation, then its Theory Details."""
    cmds = tempfile.NamedTemporaryFile("w", suffix=".cmds")
    p = Program(display, "calced", ("-context", url), {"ECCE_TEST_CALCED": cmds.name})
    problem = p.waitWindow()
    if not problem:
        before = shown(display)
        cmds.write("opentheory\n")
        cmds.flush()
        problem = p.waitWindow(before)
        if problem:
            problem = "Theory Details: " + problem
    status = p.proc.poll()
    log = p.text()
    p.stop()
    verdict("calced, details of " + code, p.started, problem, log, status)


# (name, hook command, what must be seen afterwards)
#   tool    the start feedback ends as "up"
#   modal   a modal dialog is open; it is cancelled (or the hook answers ok:
#           the window was not modal)
#   answer  the hook itself answers ok
def organizerSteps(urls, work):
    tools = [("Builder", ""), ("CalculationViewer", urls["hf"]),
             ("CalculationEditor", urls["ecceqm"]), ("Basistool", urls["ecceqm"]),
             ("Launcher", urls["ecceqm"]), ("PeriodicTable", ""),
             ("MachineBrowser", ""), ("MachineRegister", ""),
             ("MDEnergy", ""), ("MDPrepare", "")]
    steps = [(t, "start %s %s" % (t, u), "tool") for t, u in tools]
    steps += [(t, "toolsclick " + t, "modal") for t in
              ("Allocations...", "Energy Calculator...", "Batch Add from SMILES...")]
    pair = "%s %s" % (urls["ecceqm"], urls["hf"])
    steps += [("QSAR", "qsartable %s/qsar.csv %s" % (work, pair.replace(" ", ",")), "answer"),
              ("Workflow dialog", "workflowcreatedialog - new " + pair, "answer"),
              ("Preferences", "prefs open", "answer"),
              ("Examples", "examplesdialog", "answer")]
    return steps


def organizer(display, wanted):
    data, urls = campaign.localData(["ecceqm", "hf"])
    work = tempfile.mkdtemp(prefix="ecce-smoke-")
    steps = [s for s in organizerSteps(urls, work) if wanted("Organizer: " + s[0])]
    org, slow = None, 0
    try:
        for name, command, kind in steps:
            if slow == 2:                 # one fault, not one per tool
                verdict("Organizer: %s and all after it" % name, time.time(),
                        "not tried, two tools before it did not open")
                return
            started = time.time()
            if org is None:               # the first, or the last tool ended it
                org = campaign.Org(display, data)
                if not verdict("Organizer", started,
                               None if org.ready else "it does not answer",
                               org.text(), org.proc.poll()):
                    return
                started = time.time()
            seen = len(org.text())
            problem = step(org, command, kind)
            slow += bool(problem) and org.proc.poll() is None
            verdict("Organizer: " + name, started, problem, org.text()[seen:],
                    org.proc.poll())
            if org.proc.poll() is not None:
                org.stop()
                org = None
    finally:
        if org:
            org.stop()
        shutil.rmtree(data, ignore_errors=True)
        shutil.rmtree(work, ignore_errors=True)


def step(org, command, kind):
    ended = "the Organizer ended"
    seen = len(org.text())

    def reply():
        """The rest of the hook's answer line; its arguments may hold colons."""
        m = re.search(r"^ECCE_TEST_ORGANIZER: %s\b(.*)\n" % command.split()[0],
                      org.text()[seen:], re.M)
        return m and m.group(1)

    org.send(command)
    deadline = time.time() + WINDOW
    state = ""
    while time.time() < deadline:
        if org.proc.poll() is not None:
            return ended
        if kind == "tool":
            state = org.ask("toolstate", 5) or ""
            if "state=up" in state and "pending=0" in state:
                return None
            if any(re.search(rx, org.text()[seen:]) for _, rx in FAULTS):
                return "it did not open"      # and it will not: no need to wait
        elif reply():
            time.sleep(0.7)
            if org.proc.poll() is not None:
                return ended
            return None if ": ok" in reply() or command == "prefs open" \
                else "it answered" + reply()
        elif kind == "modal":
            state = org.ask("dialoginfo", 5) or ""
            if state.startswith("modal"):
                org.ask("answer cancel", 5)
                return None if org.proc.poll() is None else ended
        time.sleep(0.2)
    return "not open within %d s: %s" % (WINDOW, state.split(" busy")[0])


def earlier(path):
    """The result in the log of a run just made, printed again."""
    with open(path, errors="replace") as handle:
        text = handle.read()
    print(text)
    if MARK not in text and "every window opens" not in text:
        return 77
    # A check line of its own: the replay runs none of the run's checks, and
    # the guard (#1309) fails a script that ends well without one.
    return 0 if check_replayed(text) else 1


def check_replayed(text):
    return MARK not in text


def main():
    if os.environ.get("ECCE_SMOKE_LOG"):
        return earlier(os.environ["ECCE_SMOKE_LOG"])
    began = time.time()
    why = apps.versionMismatch()
    # The Organizer has its own part; the gateway shows no window (#93).
    names = [n for n in apps.guiBinaries()
             if n not in cases.HELPERS and n not in ("organizer", "gateway")] if not why else []
    if not names or not xdisplay.findXvfb():
        print(why or "SKIP: no installed ECCE under %s, or no Xvfb" % apps.INSTALL)
        return 77
    picks = sys.argv[1:]

    def wanted(name):
        return not picks or any(p.lower() in name.lower() for p in picks)

    settings = isolate.apply(apps.INSTALL)
    data, urls = campaign.localData(list(campaign.CODES))
    os.environ.update({"ECCE_LOCAL_DATA": data, "ECCE_NO_DATASERVER": "1", "ECCE_NO_REAP": "1"})
    jobs = [("organizer", None)]
    jobs += [("details", c) for c in urls if wanted("calced, details of " + c)]
    jobs += [("program", n) for n in names if n != "calced" and wanted(n)]
    if wanted("launcher"):
        jobs.append(("program", "launcher"))

    def work(job):
        kind, what = job
        try:
            with xdisplay.Display() as display:
                if kind == "organizer":
                    organizer(display, wanted)
                elif kind == "details":
                    details(display, what, urls[what])
                else:
                    program(display, what)
        except Exception as e:            # a fault of the test is a failure too
            verdict("%s %s" % job, time.time(), "%s: %s" % (type(e).__name__, e))

    signal.signal(signal.SIGTERM, lambda *_: sys.exit(143))
    run_tests.startBudget(540)
    pool = concurrent.futures.ThreadPoolExecutor(3)
    try:
        list(pool.map(work, jobs))
    except run_tests.BudgetExpired as e:
        verdict("the run", began, str(e))
    finally:
        # Ending the programs is also what frees a thread that waits for one.
        signal.alarm(0)
        pool.shutdown(wait=False, cancel_futures=True)
        isolate.killLeftovers(settings["ECCE_REALUSERHOME"])
        shutil.rmtree(data, ignore_errors=True)
    print("%.0f s" % (time.time() - began))
    if failed:
        print(MARK + ", ".join(failed))
        return 1
    print("every window opens")
    return 0


if __name__ == "__main__":
    sys.exit(main())
